// The menus' button prompts, for whatever is being played with: a keyboard's keys, an Xbox controller's buttons, or the
// games' own art for a PlayStation controller. The marks are drawn here and go in place of the games' textures, which
// docs/FINDINGS.md describes.

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "games.h"
#include "ps2host/platform.h"
#include "ps2host/prompt_art.h"
#include "ps2host/run.h"
#include "ps2host/texture_pack.h"

namespace open_sky {
namespace {

namespace art = ps2host::prompt_art;
namespace keys = ps2host::bindings;
namespace packs = ps2host::texture_pack;

constexpr int kScale = 4;       // of the marks, against the games' own
constexpr art::Colour kRim{150, 150, 150}, kFace{66, 66, 66}, kText{225, 225, 225}, kArrow{185, 185, 185};

// What a place in a texture shows: a button by its DualShock 2 number, or one of these.
enum Mark { kLeftStick = 16, kRightStick, kDpad, kPlus, kSlash, kOpen, kClose };

// kKeyAssign is the keyboard on the Key Assign screen, which is about missions: Escape and Space aren't Circle and
// Cross there.
enum class Style { kOriginal, kXbox, kMenuKeys, kKeyAssign };

struct Place {
    int mark;
    art::Box box;
};
struct Sheet {
    int width, height;
    std::vector<std::string> names;     // the textures it goes in place of
    std::vector<Place> places;
    bool tabs = false;                  // Last Raven's L1 to R2 tabs, with the letters cut out
    bool key_assign = false;            // only on the Key Assign screen
    bool patch = false;                 // the rest of the texture is the game's, and its buttons are light
};

art::Box Around(float x, float y, float w = 20.0f, float h = 20.0f) { return {x - w / 2, y - h / 2, x + w / 2, y + h / 2}; }

/* Nexus and Nine Breaker's, which only differ in their colours. */
Sheet Atlas(const char* name) {
    return {128, 128, {name},
            {{keys::kCircle, Around(13, 11)}, {keys::kCross, Around(39, 11)},
             {keys::kSquare, Around(65, 11)}, {keys::kTriangle, Around(91, 11)},
             {keys::kL1, Around(13, 33, 24, 16)}, {keys::kL2, Around(39, 33, 24, 16)},
             {keys::kR1, Around(65, 33, 24, 16)}, {keys::kR2, Around(91, 33, 24, 16)},
             {keys::kL3, Around(13, 55)}, {keys::kR3, Around(39, 55)},
             {kLeftStick, Around(65, 55)}, {kRightStick, Around(91, 55)},
             {keys::kUp, Around(13, 77, 18, 18)}, {keys::kDown, Around(39, 77, 18, 18)},
             {keys::kLeft, Around(65, 77, 18, 18)}, {keys::kRight, Around(91, 77, 18, 18)},
             {kDpad, Around(13, 99)}, {keys::kStart, Around(51, 98.5f, 48, 11)}, {keys::kSelect, Around(101, 98.5f, 48, 11)},
             {kPlus, Around(9, 118, 12, 12)}, {kSlash, Around(27, 118, 8, 12)},
             {kOpen, Around(47, 118, 5, 12)}, {kClose, Around(62, 118, 5, 12)}}};
}

/* The START of their headers, in a texture of all sorts. Nexus has small buttons in it as well. */
Sheet Header(const char* name, bool buttons) {
    Sheet sheet{256, 256, {name}, {{keys::kStart, {23, 161, 58, 176}}}};
    if (buttons)
        sheet.places.insert(sheet.places.end(), {{keys::kCircle, Around(10, 46, 16, 16)}, {keys::kCross, Around(28, 46, 16, 16)},
                                                 {keys::kTriangle, Around(46, 46, 16, 16)}, {keys::kSquare, Around(64, 46, 16, 16)},
                                                 {keys::kL1, {74, 39, 90, 54}}, {keys::kL2, {92, 39, 108, 54}},
                                                 {keys::kR1, {110, 39, 126, 54}}, {keys::kR2, {128, 39, 144, 54}}});
    sheet.patch = true;
    return sheet;
}

/* Last Raven's font has a row of icons in each texture, in two sizes, and the texture's name is only its icon's. */
std::vector<Sheet> LastRavenFont() {
    struct Icon {
        int mark, width;
        const char* hash;
    };
    // I haven't seen the game draw the large ones or the smaller R1, R2 and L. Their hashes are worked out from the font in
    // its memory, which gave the right ones for all the others.
    const std::vector<Icon> rows[] = {
        {{keys::kUp, 22, "69f9d66ee9ae0cc1"}, {keys::kDown, 22, "5078fe0b801f2bee"}},
        {{keys::kRight, 22, "f75df82cd1cd7aad"}, {keys::kLeft, 22, "17adc955e197c638"}},
        {{keys::kCircle, 22, "40d8f6271836f1b5"}, {keys::kCross, 22, "69dba7696d3f7415"}},
        {{keys::kSquare, 22, "8d22653d0f10167"}, {keys::kTriangle, 22, "427ae306b0eaae4a"}},
        {{keys::kR1, 26, "57e65090fccb3233"}, {keys::kR2, 26, "5d1750cdfb97c22f"}},
        {{keys::kL1, 26, "5426d41f9efa97f5"}, {keys::kL2, 26, "e4cc56d37a00c781"}},
        {{kRightStick, 22, "7cbeb9c85b4eb4fe"}, {kLeftStick, 22, "82023dfa7097589c"}},
        {{keys::kStart, 50, "31e5bf05c53e1972"}},
        {{keys::kSelect, 55, "c7b9733e2a1c09cb"}},
        {{keys::kUp, 18, "908d94aec58c1b44"}, {keys::kDown, 18, "949b0a4d4f37be4b"}, {keys::kRight, 18, "1ca16e6ac446dcc"}},
        {{keys::kLeft, 18, "e10c574ec4a0aad4"}, {keys::kCircle, 18, "f922f830ae2fd96a"}, {keys::kCross, 18, "b36bafc8769934ce"}},
        {{keys::kTriangle, 18, "e7a3f6f070b68fdb"}, {keys::kSquare, 18, "9e2de9644524d9d7"}, {keys::kR1, 22, "4be6631184781d31"}},
        {{keys::kR2, 22, "9876c439af26ccd0"}, {keys::kL1, 22, "f3e3ebc07b9c75b1"}},
        {{keys::kL2, 22, "1b24860389b0e0d1"}, {kRightStick, 18, "e65add15b75d2e62"}, {kLeftStick, 18, "bf8da6f41d5cef7d"}},
        {{keys::kStart, 40, "a5b8f0826f0a717"}},
        {{keys::kSelect, 42, "42a39626034c4ce6"}},
    };
    std::vector<Sheet> sheets;
    for (const auto& row : rows) {
        Sheet sheet{128, 64, {}, {}};
        const bool large = &row - rows < 9;
        float x = 2.0f;         // the game puts the row at (2, 2)
        for (const Icon& icon : row) {
            const float w = float(icon.width), middle = large ? 11.5f : 10.0f;
            const bool word = icon.mark == keys::kStart || icon.mark == keys::kSelect;
            const bool shoulder = icon.mark >= keys::kL2 && icon.mark <= keys::kR1;
            const float tall = word ? (large ? 13.0f : 11.0f) : shoulder ? (large ? 15.0f : 13.0f) : w - 2.0f;
            sheet.places.push_back({icon.mark, Around(x + w / 2, word || shoulder ? middle + 0.5f : middle, w - 2.0f, tall)});
            sheet.names.push_back(std::string(icon.hash) + "-55b3dedf79502d57-r" + std::to_string(icon.width) + "x22-000019d3");
            x += w;
        }
        sheets.push_back(std::move(sheet));
    }
    return sheets;
}

/* And its Key Assign screen's, which has the sticks' directions together. */
Sheet LastRavenKeyAssign() {
    Sheet sheet{256, 128, {"cd8600d329b34033-2e9de82b0192b628-00001e13"},
                {{keys::kCircle, Around(21, 12)}, {keys::kCross, Around(61, 12)}, {keys::kSquare, Around(101, 12)},
                 {keys::kTriangle, Around(141, 12)}, {keys::kR3, Around(181, 12)}, {keys::kL3, Around(221, 12)},
                 {keys::kR1, Around(21, 34, 26, 14)}, {keys::kR2, Around(61, 34, 26, 14)},
                 {keys::kL1, Around(101, 34, 26, 14)}, {keys::kL2, Around(141, 34, 26, 14)},
                 {keys::kUp, Around(21, 78, 16, 16)}, {keys::kDown, Around(61, 78, 16, 16)},
                 {keys::kRight, Around(101, 78, 16, 16)}, {keys::kLeft, Around(141, 78, 16, 16)},
                 {keys::kStart, Around(181, 77.5f, 38, 13)}, {keys::kSelect, Around(221, 77.5f, 38, 13)},
                 {keys::kR1, Around(16, 97, 26, 14)}, {keys::kR2, Around(48, 97, 26, 14)},
                 {keys::kL1, Around(80, 97, 26, 14)}, {keys::kL2, Around(112, 97, 26, 14)},
                 {kPlus, Around(133, 97, 10, 10)}, {kSlash, Around(175, 96.5f, 12, 11)}, {kSlash, Around(217, 96.5f, 12, 11)},
                 {kSlash, Around(9, 112.5f, 12, 11)}, {kSlash, Around(51, 112.5f, 12, 11)}, {kPlus, Around(93, 113, 10, 10)}}};
    const std::pair<int, int> directions[] = {{kRightStick, keys::kUp}, {kRightStick, keys::kDown}, {kRightStick, keys::kRight},
                                              {kRightStick, keys::kLeft}, {kLeftStick, keys::kUp}, {kLeftStick, keys::kDown},
                                              {kLeftStick, keys::kRight}, {kLeftStick, keys::kLeft}};
    for (int i = 0; i < 8; ++i) {
        // the first two are at the end of the second row, and the rest fill the third
        const float x = i < 2 ? 173.0f + 40.0f * i : 12.0f + 40.0f * (i - 2), y = i < 2 ? 34.0f : 56.0f;
        sheet.places.push_back({directions[i].first, Around(x, y)});
        sheet.places.push_back({directions[i].second, Around(x + 19, y, 16, 16)});
    }
    sheet.key_assign = true;
    return sheet;
}

Sheet LastRavenTabs() {
    return {64, 64, {"fdee1e92fb3bf4e7-8841b650708104f9-00001994"},
            {{keys::kL1, {33, 28, 63, 39}}, {keys::kL2, {33, 40, 63, 51}}, {keys::kR1, {2, 52, 32, 63}}, {keys::kR2, {33, 52, 63, 63}}},
            true};
}

/* The key that does a button's job, 0 for none. */
int KeyFor(int button, Style style) {
    if (style == Style::kMenuKeys && button == keys::kCross) return VK_SPACE;
    if (style == Style::kMenuKeys && button == keys::kCircle) return VK_ESCAPE;
    return keys::GameKeys().physical[button];
}

void Letters(art::Canvas& c, const std::string& text, const art::Box& b, art::Colour colour = kText) {
    art::Text(c, text, b.x0, b.y0, b.x1, b.y1, colour, 0.62f);
}

art::Box Inside(const art::Box& b, float by) { return {b.x0 + by, b.y0 + by, b.x1 - by, b.y1 - by}; }

void Disc(art::Canvas& c, const art::Box& b) {
    c.RoundedBox(b.x0, b.y0, b.x1, b.y1, b.W() / 2, kRim);
    const art::Box face = Inside(b, 1.0f);
    c.RoundedBox(face.x0, face.y0, face.x1, face.y1, face.W() / 2, kFace);
}

void Cap(art::Canvas& c, const art::Box& b) {
    c.RoundedBox(b.x0, b.y0, b.x1, b.y1, 2.5f, kRim);
    c.RoundedBox(b.x0 + 1.0f, b.y0 + 1.0f, b.x1 - 1.0f, b.y1 - 2.0f, 1.8f, kFace);
}

void KeyLabel(art::Canvas& c, const art::Box& b, int vk) {
    if (vk == VK_ESCAPE) Letters(c, "ESC", b);
    else if (const char* name = keys::KeyName(vk); name && b.W() > b.H() * 2.0f) Letters(c, name, b);
    else art::KeyCap(c, Inside(b, 1.5f), vk, art::Tint::kKey, 1.4f);
}

void Arrow(art::Canvas& c, const art::Box& b, int button) {
    // pointing up, a quarter turn clockwise for each button from Up
    const art::Point unit[] = {{0, -0.5f}, {0.44f, -0.05f}, {0.17f, -0.05f}, {0.17f, 0.5f},
                               {-0.17f, 0.5f}, {-0.17f, -0.05f}, {-0.44f, -0.05f}};
    std::vector<art::Point> head, shaft;
    for (int i = 0; i < 7; ++i) {
        art::Point p = unit[i];
        for (int turn = keys::kUp; turn < button; ++turn) p = {-p.y, p.x};
        p = {b.Cx() + p.x * b.W(), b.Cy() + p.y * b.H()};
        if (i == 0 || i == 1 || i == 6) head.push_back(p);
        if (i >= 2 && i <= 5) shaft.push_back(p);
    }
    c.Polygon(head, kArrow);
    c.Polygon(shaft, kArrow);
}

void Draw(art::Canvas& c, const Place& place, Style style) {
    const art::Box& b = place.box;
    const int mark = place.mark;
    const bool keyboard = style != Style::kXbox;
    switch (mark) {
        case keys::kUp: case keys::kRight: case keys::kDown: case keys::kLeft: Arrow(c, b, mark); return;
        case kPlus:
            c.Strokes({{{b.x0 + 1, b.Cy()}, {b.x1 - 1, b.Cy()}}, {{b.Cx(), b.y0 + 1}, {b.Cx(), b.y1 - 1}}}, 1.6f, kArrow);
            return;
        case kSlash: c.Strokes({{{b.x0 + 1, b.y1 - 1}, {b.x1 - 1, b.y0 + 1}}}, 1.4f, kArrow); return;
        case kOpen: c.Strokes({{{b.x1 - 1, b.y0 + 1}, {b.x0 + 1, b.Cy()}, {b.x1 - 1, b.y1 - 1}}}, 1.4f, kArrow); return;
        case kClose: c.Strokes({{{b.x0 + 1, b.y0 + 1}, {b.x1 - 1, b.Cy()}, {b.x0 + 1, b.y1 - 1}}}, 1.4f, kArrow); return;
        case kDpad:
            c.RoundedBox(b.Cx() - 3.5f, b.y0, b.Cx() + 3.5f, b.y1, 1.0f, kRim);
            c.RoundedBox(b.x0, b.Cy() - 3.5f, b.x1, b.Cy() + 3.5f, 1.0f, kRim);
            return;
        case kLeftStick:
            if (style == Style::kKeyAssign) {
                const float w = b.W() / 3;
                const std::pair<const char*, art::Point> cluster[] = {
                    {"W", {b.Cx(), b.Cy() - w / 2}}, {"A", {b.Cx() - w, b.Cy() + w / 2}},
                    {"S", {b.Cx(), b.Cy() + w / 2}}, {"D", {b.Cx() + w, b.Cy() + w / 2}}};
                for (const auto& [letter, at] : cluster) {
                    const art::Box key = Around(at.x, at.y, w - 0.4f, w - 0.4f);
                    c.RoundedBox(key.x0, key.y0, key.x1, key.y1, 1.0f, kRim);
                    art::Text(c, letter, key.x0, key.y0, key.x1, key.y1, kFace, 0.85f, 0.9f);
                }
                return;
            }
            Disc(c, b);
            Letters(c, "L", b);
            return;
        case kRightStick:
            if (style == Style::kKeyAssign) {
                const float w = b.W() * 0.3f;
                c.RoundedOutline(b.Cx() - w, b.y0 + 1, b.Cx() + w, b.y1 - 1, w, 1.4f, kText);
                c.Strokes({{{b.Cx(), b.y0 + 4}, {b.Cx(), b.y0 + 7}}}, 1.6f, kText);
                return;
            }
            // nothing on the keyboard moves it in a menu
            Disc(c, b);
            Letters(c, "R", b);
            return;
        default: break;
    }
    const int key = keyboard ? KeyFor(mark, style) : 0;
    if (key || mark < keys::kTriangle) {
        const bool stick = mark == keys::kL3 || mark == keys::kR3;
        if (stick && !key) Disc(c, b);
        else Cap(c, b);
        if (key) KeyLabel(c, {b.x0, b.y0, b.x1, b.y1 - 1.0f}, key);
        else if (mark == keys::kStart) art::MenuMark(c, {b.x0, b.y0 - 2, b.x1, b.y1 + 1}, kText, 1.2f);
        else if (mark == keys::kSelect) art::ViewMark(c, {b.x0, b.y0 - 2, b.x1, b.y1 + 1}, kText, 1.0f);
        else Letters(c, keys::ButtonName(mark, keyboard ? keys::Style::kPlayStation : keys::Style::kXbox), b);
        return;
    }
    Disc(c, b);
    const float in = b.W() * 0.2f;
    art::Button(c, Inside(b, in), mark, keyboard ? keys::Style::kPlayStation : keys::Style::kXbox, art::Tint::kOwn, 1.6f);
}

std::string Label(int button, Style style) {
    if (style == Style::kXbox) return keys::ButtonName(button, keys::Style::kXbox);
    if (KeyFor(button, style) == VK_ESCAPE) return "ESC";
    const char* name = keys::KeyName(KeyFor(button, style));
    return name ? name : keys::ButtonName(button, keys::Style::kPlayStation);
}

/* The button's name, in dark letters on a light button that covers the game's. */
void DrawLight(art::Canvas& c, const Place& place, Style style) {
    const art::Box& b = place.box;
    const int key = style == Style::kXbox ? 0 : KeyFor(place.mark, style);
    const bool face = place.mark >= keys::kTriangle && !key;
    const art::Box in = Inside(b, 1.0f);
    c.RoundedBox(b.x0, b.y0, b.x1, b.y1, face ? b.W() / 2 : 0.0f, {30, 30, 30});
    c.RoundedBox(in.x0, in.y0, in.x1, in.y1, face ? in.W() / 2 : 1.0f, kArrow);
    if (style == Style::kXbox && place.mark == keys::kStart) art::MenuMark(c, in, kFace, 1.5f);
    else if (key == VK_SPACE) art::SpaceMark(c, in, kFace, 1.5f);
    else art::Text(c, Label(place.mark, style), in.x0, in.y0, in.x1, in.y1, kFace, 0.6f, 1.2f);
}

std::vector<std::uint32_t> Pixels(const Sheet& sheet, Style style) {
    // a patch is as large as the texture, so the game's part of it looks the same as before
    art::Canvas canvas(sheet.width, sheet.height, sheet.patch ? 1 : kScale);
    if (sheet.patch) {
        for (const Place& place : sheet.places) DrawLight(canvas, place, style);
        return canvas.Pixels();
    }
    if (!sheet.tabs) {
        for (const Place& place : sheet.places) Draw(canvas, place, style);
        return canvas.Pixels();
    }
    // The frames and the pointer that share this texture have to be drawn again too.
    constexpr art::Colour grey{128, 128, 128};
    const auto frame = [&](float x0, float y0, float x1, float y1, float side) {
        canvas.RoundedBox(x0, y0, x0 + side, y1, 0, grey);
        canvas.RoundedBox(x1 - side, y0, x1, y1, 0, grey);
        canvas.RoundedBox(x0, y0, x1, y0 + 1, 0, grey);
        canvas.RoundedBox(x0, y1 - 1, x1, y1, 0, grey);
    };
    frame(1, 1, 57, 21, 4);
    frame(1, 23, 27, 43, 3);
    canvas.Polygon({{7, 45}, {13, 51}, {1, 51}}, grey);
    art::Canvas letters(sheet.width, sheet.height, kScale);
    for (const auto& [button, b] : sheet.places) {
        canvas.RoundedBox(b.x0, b.y0, b.x1, b.y1, 0, grey);
        Letters(letters, Label(button, style), b);
    }
    std::vector<std::uint32_t> pixels = canvas.Pixels();
    const std::vector<std::uint32_t> cut = letters.Pixels();
    for (std::size_t i = 0; i < pixels.size(); ++i)
        pixels[i] = (pixels[i] & 0xFFFFFF) | (pixels[i] >> 24) * (128 - (cut[i] >> 24)) / 128 << 24;
    return pixels;
}

std::vector<Sheet> g_sheets;
ps2host::GuestFunction g_key_assign;
bool g_key_assign_shown = false;
u64 g_key_assign_frame = 0;

void KeyAssign(lifted::Context& c) {
    g_key_assign_shown = true;
    g_key_assign_frame = ps2host::FrameNumber();
    g_key_assign(c);
}

Style StyleNow(bool keys_or_mouse) {
    static u64 keys_frame = 0;
    static bool keys_used = false;
    if (keys_or_mouse) keys_frame = ps2host::FrameNumber(), keys_used = true;
    u64 frame = 0;
    ps2host::InputDevice device = ps2host::LastInputDevice(&frame);
    if (keys_used && (device == ps2host::InputDevice::kNone || keys_frame >= frame)) device = ps2host::InputDevice::kKeyboard;

    ps2host::HostPadState pad;
    const bool plugged_in = ps2host::HostPad(&pad);
    if (device == ps2host::InputDevice::kNone) {
        // Before anything is pressed. A run without a window has nobody to prompt.
        if (!ps2host::WindowOpen()) return Style::kOriginal;
        device = plugged_in ? ps2host::InputDevice::kController : ps2host::InputDevice::kKeyboard;
    }
    if (device == ps2host::InputDevice::kController)
        return plugged_in && pad.family == ps2host::ControllerFamily::kPlayStation ? Style::kOriginal : Style::kXbox;
    // the screen runs every other frame, so a few without it means it's gone
    return g_key_assign_shown && ps2host::FrameNumber() - g_key_assign_frame <= 8 ? Style::kKeyAssign : Style::kMenuKeys;
}

}  // namespace

void UpdatePrompts(bool keys_or_mouse) {
    static Style shown = Style::kOriginal;
    static keys::Table bound = keys::GameKeys();
    static std::map<Style, std::vector<std::shared_ptr<const packs::Image>>> drawn;
    const Style style = StyleNow(keys_or_mouse);
    const bool rebound = !keys::Same(bound, keys::GameKeys());
    if (rebound) {
        bound = keys::GameKeys();
        drawn.clear();
    }
    if (style == shown && !rebound) return;
    shown = style;

    auto& images = drawn[style];
    if (images.empty())
        for (const Sheet& sheet : g_sheets) {
            const Style of = sheet.key_assign && style == Style::kMenuKeys ? Style::kKeyAssign : style;
            // no image gives the game its own art back
            if (of == Style::kOriginal) images.push_back(nullptr);
            else if (sheet.patch) images.push_back(packs::MakePatch(Pixels(sheet, of), u32(sheet.width), u32(sheet.height)));
            else images.push_back(packs::MakeImage(Pixels(sheet, of), u32(sheet.width * kScale), u32(sheet.height * kScale)));
        }
    for (std::size_t i = 0; i < g_sheets.size(); ++i)
        for (const std::string& name : g_sheets[i].names) packs::SetOverride(name, images[i]);
}

void RegisterPrompts(const Prompts& game, const ps2host::OverlayEntry* overlays, std::size_t overlay_count) {
    if (!game.atlas) {
        g_sheets = LastRavenFont();
        g_sheets.push_back(LastRavenTabs());
        g_sheets.push_back(LastRavenKeyAssign());
        return;
    }
    g_sheets = {Atlas(game.atlas), Header(game.header, game.header_buttons)};
    for (std::size_t i = 0; i < overlay_count; ++i)
        if (std::string(overlays[i].name) == game.overlay) {
            g_key_assign = Original(overlays[i].table, overlays[i].count, game.key_assign);
            ps2host::OverrideInOverlay(game.overlay, game.key_assign, KeyAssign, "Key Assign's prompts");
        }
}

}  // namespace open_sky
