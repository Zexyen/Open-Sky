// Any picture shape, from the engine's "aspect" setting. The camera sees more of the world, more to the sides in a
// wider picture and more above and below in a narrower one, and the 2D goes back to its 4:3 shape in the packets the
// games send. At 4:3 nothing here changes anything. docs/FINDINGS.md has what this relies on.

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "games.h"
#include "ps2host/hud.h"
#include "ps2host/memory.h"
#include "ps2host/run.h"
#include "ps2host/settings.h"

namespace open_sky {
namespace {

using u64 = std::uint64_t;
using ps2host::hud::Anchor;

const Widescreen* g_game = nullptr;

float Float(u32 bits) {
    float value;
    std::memcpy(&value, &bits, 4);
    return value;
}

u32 Bits(float value) {
    u32 bits;
    std::memcpy(&bits, &value, 4);
    return bits;
}

u32 Read(u32 address) { return u32(ps2host::GuestMemory().Read(address, 4)); }
float ReadFloat(u32 address) { return Float(Read(address)); }
void WriteFloat(u32 address, float value) { ps2host::GuestMemory().Write(address, Bits(value), 4); }

/* What a 4:3 picture is brought in by to keep its shape: x in a wider one, y in a narrower one. */
struct Scale {
    float x = 1.0f, y = 1.0f;
    bool active() const { return x < 1.0f || y < 1.0f; }
};

Scale Current() {
    // every packet asks, and it's a setting parsed from text
    static thread_local u64 frame = ~u64(0);
    static thread_local Scale scale;
    if (const u64 now = ps2host::FrameNumber(); now != frame) {
        frame = now;
        const float wider = ps2host::hud::Wider();
        scale = {std::min(1.0f, 1.0f / wider), std::min(1.0f, wider)};
        // a window a pixel off 4:3 is still 4:3
        if (std::fabs(wider - 1.0f) < 0.002f) scale = {};
    }
    return scale;
}

// ------------------------------------------------------------ the 2D

/* Everything on screen is drawn around the GS's (2048, 2048), in split screen too: only offscreen targets aren't. */
constexpr int kCentre = 2048 << 4;

/* Where a piece of 2D goes, and for a marker the point of the 3D it's on. */
struct Scope {
    Draw draw = Draw::kPage;
    int x = 0, y = 0;
    bool has_point = false;
};
Scope g_scope;

// Last Raven's 2D waits in a display list that VIF1's thread sends later, so what drew it is looked up by address.
struct Span {
    u32 end;
    Scope scope;
};
std::map<u32, Span> g_spans;        // by start
u32 g_list_base = 0, g_list_end = 0;    // the list the last of them is in, and where it ended
std::mutex g_lock;                  // for these and the HUD editor

/* An x and y in a packet, or a u and v: in a word each, or both in one. */
struct Pair {
    u32* word = nullptr;
    bool packed = false;
    u32 mask = 0xFFFF;
    int Get(int axis) const { return int(word[packed ? axis : 0] >> (packed ? 0 : 16 * axis) & mask); }
    void Set(int axis, int to) const {
        const u32 value = u32(std::clamp(to, 0, int(mask)));
        u32& at = word[packed ? axis : 0];
        const int shift = packed ? 0 : 16 * axis;
        at = (at & ~(mask << shift)) | value << shift;
    }
};

struct Vertex {
    Pair at, texel;     // no texel without UV
    int X() const { return at.Get(0); }
    int Y() const { return at.Get(1); }
    void Set(int x, int y) const {
        at.Set(0, x);
        at.Set(1, y);
    }
};

int About(int value, int centre, float k) { return int(std::lround(float(centre) + float(value - centre) * k)); }

/* Follows one path's GIF packets, which may come in pieces, and places what they draw. */
class Placer {
public:
    void Words(u32* words, u32 count, const Scale& scale, const Scope& scope) {
        for (u32 i = 0; i + 4 <= count; i += 4) Quadword(words + i, scale, scope);
        Flush(scale, scope);
    }

    /* Forgets the packet it was in, when what comes next isn't followed. The menus can end meanwhile too, and a mission's
       SCISSOR narrowed like a menu's left old pictures at the sides of Nexus's area map (#20). */
    void Stop() {
        at_ = end_ = 0;
        menu_[0] = menu_[1] = false;
    }

private:
    u64 registers_ = 0;
    u32 format_ = 0, per_loop_ = 1, at_ = 0, end_ = 0;      // the packet being read
    u32 prim_ = 0;
    u32 texture_[2] = {};                                   // TBP0
    int offset_x_[2] = {}, offset_y_[2] = {};
    bool menu_[2] = {};                                     // drawing to the menus' 640x448
    Pair texel_;
    float q_ = 1.0f;
    bool perspective_ = false;
    std::vector<Vertex> group_;                             // what's drawn with one PRIM and one texture

    void Quadword(u32* q, const Scale& scale, const Scope& scope) {
        const u64 low = u64(q[0]) | u64(q[1]) << 32, high = u64(q[2]) | u64(q[3]) << 32;
        if (at_ == end_) {
            // Bits 16 to 45 of a header are always 0. If they aren't, this started in the middle of an upload, as the
            // picture's shape changed there, and these are pixels.
            if (low >> 16 & 0x3FFFFFFF) return;
            format_ = u32(low >> 58) & 3;
            per_loop_ = low >> 60 ? u32(low >> 60) : 16;
            registers_ = high;
            at_ = 0;
            end_ = u32(low & 0x7FFF) * (format_ >= 2 ? 1 : per_loop_);
            Flush(scale, scope);
            if (low >> 46 & 1) prim_ = u32(low >> 47) & 0x7FF;
            return;
        }
        if (format_ >= 2) {         // pixels
            ++at_;
            return;
        }
        const u32 reg = Next();
        if (format_ == 1) {         // two registers a quadword
            Register(reg, q, scale, scope);
            if (at_ < end_) Register(Next(), q + 2, scale, scope);
        } else if (reg == 0xE) {
            Register(q[2] & 0xFF, q, scale, scope);
        } else if (IsVertex(reg)) {
            Add({q, true});
        } else if (reg == 2) {
            q_ = Float(q[2]);
        } else if (reg == 3) {
            texel_ = {q, true, 0x3FFF};
        } else if (reg == 0 || reg == 6 || reg == 7) {
            Register(reg, q, scale, scope);
        }
    }

    u32 Next() { return u32(registers_ >> (4 * (at_++ % per_loop_))) & 0xF; }
    static bool IsVertex(u32 reg) { return reg == 0x4 || reg == 0x5 || reg == 0xC || reg == 0xD; }

    void Add(const Pair& at) {
        group_.push_back({at, std::exchange(texel_, {})});
        if ((prim_ & 0x110) == 0x10 && std::fabs(q_ - 1.0f) > 1e-4f) perspective_ = true;
    }

    void Register(u32 reg, u32* d, const Scale& scale, const Scope& scope) {
        if (IsVertex(reg)) return Add({d, false});
        if (reg == 0x01) {
            q_ = Float(d[1]);
        } else if (reg == 0x03) {
            texel_ = {d, false, 0x3FFF};
        } else if (reg == 0x00) {
            Flush(scale, scope);
            prim_ = d[0] & 0x7FF;
        } else if (reg == 0x06 || reg == 0x07) {
            Flush(scale, scope);
            texture_[reg - 0x06] = d[0] & 0x3FFF;
        } else if (reg == 0x18 || reg == 0x19) {
            Flush(scale, scope);
            offset_x_[reg - 0x18] = int(d[0] & 0xFFFF);
            offset_y_[reg - 0x18] = int(d[1] & 0xFFFF);
            // a view in one of the menus' windows has its middle there instead
            if (menu_[reg - 0x18] && !OnScreen(offset_y_[reg - 0x18])) {
                d[0] = (d[0] & ~0xFFFFu) | u32(About(int(d[0] & 0xFFFF), kCentre - (320 << 4), scale.x));
                d[1] = (d[1] & ~0xFFFFu) | u32(About(int(d[1] & 0xFFFF), kCentre - (224 << 4), scale.y));
            }
        } else if ((reg == 0x40 || reg == 0x41) && menu_[reg - 0x40]) {
            Flush(scale, scope);
            Window(d[0], 320, scale.x);
            Window(d[1], 224, scale.y);
        } else if (reg == 0x4C || reg == 0x4D) {
            Flush(scale, scope);
            menu_[reg - 0x4C] = (d[0] >> 16 & 0x3F) == 10;
        }
    }

    /* One direction of a SCISSOR, unless it's the whole picture. */
    static void Window(u32& ends, int half, float k) {
        const int from = int(ends & 0x7FF), to = int(ends >> 16 & 0x7FF) + 1;
        if (from == 0 && to >= 2 * half) return;
        ends = u32(About(from, half, k)) | u32(About(to, half, k) - 1) << 16;
    }

    /* The 448 lines of a menu, the 224 of a mission, and its quarters. */
    static bool OnScreen(int offset_y) {
        const int line = offset_y >> 4;
        return line == 1824 || line == 1936 || line == 1992 || line == 1880;
    }

    void Flush(const Scale& scale, const Scope& scope) {
        if (!group_.empty()) Place(scale, scope);
        group_.clear();
        perspective_ = false;
        texel_ = {};
    }

    void Place(const Scale& scale, const Scope& scope) const {
        if (scope.draw == Draw::kFull) return;
        const u32 context = prim_ >> 9 & 1, type = prim_ & 7;
        const bool sprite = type == 6, textured = prim_ & 0x10;
        const int left = offset_x_[context], top = offset_y_[context] & ~15;
        if (!OnScreen(top)) return;
        // the menus' floor shadows are in here too, already projected
        if (perspective_ && !sprite) return;

        int x0 = 0xFFFF, x1 = 0, y0 = 0xFFFF, y1 = 0;
        for (const Vertex& v : group_) {
            x0 = std::min(x0, v.X()), x1 = std::max(x1, v.X());
            y0 = std::min(y0, v.Y()), y1 = std::max(y1, v.Y());
        }
        const bool view = left == 1920 << 4 || left == 1664 << 4;       // half the screen
        const int half = view ? 128 << 4 : kCentre - left, half_y = view && top != 1936 << 4 ? 56 << 4 : kCentre - top;
        constexpr int kSlack = 2 << 4;
        const bool wide = scale.x < 1.0f;
        const int before = wide ? x0 - (kCentre - half) : y0 - (kCentre - half_y);      // what's left before and after
        const int after = wide ? kCentre + half - x1 : kCentre + half_y - y1;
        const bool whole = before <= kSlack && after <= kSlack;
        // Fades, clears, noise and copies of the picture cover all of it, whatever its shape. One sprite of exactly
        // that size with a picture of its own is title art, and keeps its shape.
        const bool art = sprite && textured && group_.size() == 2 && before >= -kSlack && after >= -kSlack;
        if ((textured && IsScreen(texture_[context], whole)) || (whole && !art)) return;

        if (scope.draw == Draw::kMarker) {
            if (!sprite) return;        // the lines come from the 3D as they are
            for (std::size_t i = 0; i + 1 < group_.size(); i += 2) {
                const Vertex &a = group_[i], &b = group_[i + 1];
                const int x = scope.has_point ? scope.x : (a.X() + b.X()) / 2;
                const int y = scope.has_point ? scope.y : (a.Y() + b.Y()) / 2;
                for (const Vertex& v : {a, b}) v.Set(About(v.X(), x, scale.x), About(v.Y(), y, scale.y));
            }
            return;
        }

        // Last Raven's menus have a shade over all of the picture, in quarters and in a frame of eight.
        if (g_game->list && sprite && scope.draw == Draw::kPage && half == 320 << 4) {
            const bool sides = x0 - left < 16 || kCentre + half - x1 < 16, ends = y0 - top < 16 || kCentre + half_y - y1 < 16;
            const bool across = std::abs(x0 + x1 - 2 * kCentre) <= 16 && x1 - x0 == 512 << 4;
            const bool down = std::abs(y0 + y1 - 2 * kCentre) <= 16 && y1 - y0 == 320 << 4;
            const bool quarter = x1 - x0 == half && y1 - y0 == half_y, corner = x1 - x0 == 64 << 4 && y1 - y0 == 64 << 4;
            if ((sides && ends && (quarter || corner)) || (ends && across) || (sides && down)) return;
        }

        int centre = kCentre;
        Anchor anchor = Anchor::kCentre;
        // What the edge of the 4:3 picture hid stays hidden: panels wait there to slide in, and some art is too big.
        bool hidden = x1 < kCentre - half + 16 || x0 > kCentre + half - 16 ||
                            y1 < kCentre - half_y + 16 || y0 > kCentre + half_y - 16;
        // A little further in than the edge, as what masks the loading screen's light stops two pixels short of it.
        if (scope.draw == Draw::kPage && !hidden && (before < -kSlack || after < -kSlack)) {
            const int reach = (wide ? half : half_y) - kSlack;
            Clip(wide ? 0 : 1, kCentre - reach, kCentre + reach);
        }
        if (scope.draw == Draw::kHud && !hidden) {
            if (g_game->views && Read(g_game->views) > 1) {     // each player's half has its own middle
                centre += (x0 + x1) / 2 < kCentre ? -(half / 2) : half / 2;
            } else {
                ps2host::hud::ElementId id;
                id.context = id.object = g_game->hud;
                ps2host::hud::CellOf(float((x0 + x1) / 2 - left) / 16.0f, float((y0 + y1) / 2 - top) / 16.0f, id.cell);
                std::lock_guard<std::mutex> hold(g_lock);
                ps2host::hud::Seen(id);
                anchor = ps2host::hud::AnchorOf(id);
                hidden = ps2host::hud::Hidden(id);      // it blinks when it's picked in the editor
            }
        }
        for (const Vertex& v : group_) {
            if (hidden) v.Set(0, 0);
            else v.Set(ps2host::hud::PlaceGs(v.X(), centre, half, scale.x, anchor), About(v.Y(), kCentre, scale.y));
        }
    }

    /* Cuts upright rectangles off at `low` and `high`, across (axis 0) or down (1). */
    void Clip(int axis, int low, int high) const {
        const bool sprite = (prim_ & 7) == 6;
        if (!sprite && group_.size() != 4) return;
        if ((prim_ & 0x10) && !group_[0].texel.word) return;
        const auto along = [&](const Vertex& v) { return v.at.Get(axis); };
        std::vector<std::pair<int, int>> cut;           // each vertex's new place and texel
        for (std::size_t i = 0; i < group_.size(); ++i) {
            const Vertex& v = group_[i];
            // the corner across from it
            const Vertex* other = nullptr;
            if (sprite) other = &group_[std::min(i ^ 1, group_.size() - 1)];
            else
                for (const Vertex& w : group_)
                    if (w.at.Get(1 - axis) == v.at.Get(1 - axis) && along(w) != along(v)) other = &w;
            if (!other) return;                         // it's turned
            const int to = std::clamp(along(v), low, high), span = along(*other) - along(v);
            const int texel = v.texel.word ? v.texel.Get(axis) : 0;
            const int texels = v.texel.word && other->texel.word ? other->texel.Get(axis) - texel : 0;
            cut.push_back({to, span ? texel + int(std::lround(float(to - along(v)) * float(texels) / float(span))) : texel});
        }
        for (std::size_t i = 0; i < group_.size(); ++i) {
            group_[i].at.Set(axis, cut[i].first);
            if (group_[i].texel.word) group_[i].texel.Set(axis, cut[i].second);
        }
    }

    /* A mission's two frame buffers, or the menus' and Last Raven's copy, where there can be other textures too. */
    static bool IsScreen(u32 texture, bool whole) {
        return texture == 0x0000 || texture == 0x0700 || (whole && (texture == 0x1180 || texture == 0x3000));
    }
};

/* What drew the words at `from`, for the 2D that comes from Last Raven's display list. */
Scope ScopeAt(u32 from) {
    std::lock_guard<std::mutex> hold(g_lock);
    auto after = g_spans.upper_bound(from & 0x1FFFFFFF);
    if (after == g_spans.begin()) return {};
    const Span& span = std::prev(after)->second;
    return (from & 0x1FFFFFFF) < span.end ? span.scope : Scope{};
}

/* Where the display list has got to. */
u32 ListEnd() {
    const u32 list = Read(g_game->list);
    return list ? Read(list + 8) & 0x1FFFFFFF : 0;
}

/* Forgets what drew the last picture that used this list, once a new one has started in it. The two lists take turns, and
   what's drawn before the HUD can reach where the HUD was last time, so a turn made parts of the lock-on box jump (#14). */
void StartList(u32 start) {
    const u32 list = Read(g_game->list), base = Read(list) & 0x1FFFFFFF;
    if (base == g_list_base && start >= g_list_end) return;
    std::lock_guard<std::mutex> hold(g_lock);
    g_spans.erase(g_spans.lower_bound(base), g_spans.lower_bound(base + Read(list + 4)));
    g_list_base = base;
    g_list_end = start;
}

// ------------------------------------------------------------ the games' functions

ps2host::GuestFunction g_view_screen, g_update_view, g_begin_view, g_cull_planes, g_movie, g_point[2];

/* sceVu0ViewScreenMatrix(a0 to, f12 distance, f13 x scale, f14 y scale, f15 x, f16 y, ...) */
void ViewScreen(lifted::Context& c) {
    const Scale s = Current();
    const float x = Float(c.f[13]), y = Float(c.f[14]);
    // Nexus and Nine Breaker make their shadow and reflection textures with this too. Those have square pixels, and
    // what's on screen doesn't.
    const bool offscreen = !g_game->list && (y < 0.0f || y >= x);
    if (s.active() && !offscreen) {
        c.f[13] = Bits(x * s.x);
        c.f[14] = Bits(y * s.y);
        // a menu's view that isn't in the middle belongs to a window, and moves with it
        c.f[15] = Bits(2048.0f + (Float(c.f[15]) - 2048.0f) * s.x);
        c.f[16] = Bits(2048.0f + (Float(c.f[16]) - 2048.0f) * s.y);
    }
    g_view_screen(c);
}

/* Nexus and Nine Breaker's mission camera, which makes its matrices itself. */
void UpdateView(lifted::Context& c) {
    g_update_view(c);
    const Scale s = Current();
    if (!s.active()) return;
    for (const u32 matrix : {g_game->view_screen_matrix, g_game->clip_screen_matrix}) {
        WriteFloat(matrix, ReadFloat(matrix) * s.x);
        WriteFloat(matrix + 0x14, ReadFloat(matrix + 0x14) * s.y);
    }
}

/* They've just worked out what a view can see, for 4:3, and are about to go through the models. */
void BeginView(lifted::Context& c) {
    const Scale s = Current();
    const u32 camera = Read(g_game->cull_camera);
    if (s.active() && camera) {
        const float distance = ReadFloat(camera + 0xFC);
        const float x = 320.0f / distance / s.x, y = 224.0f / distance / s.y;
        const float angle_x = std::atan(x), angle_y = std::atan(y);
        const float values[] = {std::sin(angle_x), std::cos(angle_x), std::sin(angle_y), std::cos(angle_y), angle_x,
                                angle_y, std::sqrt(1.0f + y * y), y, std::sqrt(1.0f + x * x), x};
        for (u32 i = 0; i < std::size(values); ++i) WriteFloat(g_game->cull + 4 * i, values[i]);
    }
    g_begin_view(c);
}

/* Last Raven's: the camera's sides, from the scales it keeps next to them. */
void CullPlanes(lifted::Context& c) {
    const Scale s = Current();
    const u32 scales = u32(c.r[4]) + 0x2CC;
    const float x = ReadFloat(scales), y = ReadFloat(scales + 4);
    WriteFloat(scales, x * s.x);
    WriteFloat(scales + 4, y * s.y);
    g_cull_planes(c);
    WriteFloat(scales, x);
    WriteFloat(scales + 4, y);
}

/* DF_CALC_ScreenPoint(a0 from, a1 to) and ScreenPointEx(a0 to, ...): where a marker goes. */
template <int kWhich>
void ScreenPoint(lifted::Context& c) {
    const u32 to = u32(c.r[kWhich ? 4 : 5]);
    g_point[kWhich](c);
    if (g_scope.draw != Draw::kMarker) return;
    g_scope.x = int(Read(to));
    g_scope.y = int(Read(to + 4));
    g_scope.has_point = true;
}

/* The films are 4:3 pictures drawn straight into the frame buffer, so the window goes to 4:3 while one plays. */
void Movie(lifted::Context& c) {
    const std::string aspect = ps2host::Setting("aspect", "4:3");
    if (aspect != "4:3") ps2host::RunWindowAspect("4:3");
    g_movie(c);
    // unless another one was picked meanwhile
    if (aspect != "4:3" && ps2host::Setting("aspect", "4:3") == "4:3") ps2host::RunWindowAspect(aspect);
}

constexpr std::size_t kMostScoped = 12;
struct {
    ps2host::GuestFunction original;
    Draw draw;
} g_scoped[kMostScoped];

template <std::size_t kSlot>
void Scoped(lifted::Context& c) {
    const Scope outer = std::exchange(g_scope, Scope{g_scoped[kSlot].draw});
    if (g_scoped[kSlot].draw == Draw::kHud) {
        std::lock_guard<std::mutex> hold(g_lock);
        ps2host::hud::EditorInput();
    }
    const u32 start = g_game->list ? ListEnd() : 0;
    if (start) StartList(start);
    g_scoped[kSlot].original(c);
    if (const u32 end = start ? ListEnd() : 0; end > start) {
        std::lock_guard<std::mutex> hold(g_lock);
        // what it called counts as its own
        g_spans.erase(g_spans.lower_bound(start), g_spans.lower_bound(end));
        g_spans[start] = {end, g_scope};
        g_list_end = end;
    }
    g_scope = outer;
}

template <std::size_t... kSlots>
void OverrideScoped(std::size_t slot, u32 address, std::index_sequence<kSlots...>) {
    static constexpr ps2host::GuestFunction functions[] = {Scoped<kSlots>...};
    ps2host::Override(address, functions[slot], "widescreen: 2D");
}

}  // namespace

void RegisterWidescreen(const Widescreen& game, const ps2host::FunctionEntry* functions, std::size_t count) {
    g_game = &game;
    const auto hook = [&](u32 address, ps2host::GuestFunction function, ps2host::GuestFunction* original) {
        if (!address) return;
        *original = Original(functions, count, address);
        if (function) ps2host::Override(address, function, "widescreen");
    };
    hook(game.view_screen, ViewScreen, &g_view_screen);
    hook(game.update_view, UpdateView, &g_update_view);
    hook(game.begin_view, BeginView, &g_begin_view);
    hook(game.cull_planes, CullPlanes, &g_cull_planes);
    hook(game.screen_point, ScreenPoint<0>, &g_point[0]);
    hook(game.screen_point_ex, ScreenPoint<1>, &g_point[1]);
    hook(game.movie, Movie, &g_movie);
    std::size_t slot = 0;
    const auto scoped = [&](u32 address, Draw draw) {
        if (!address) return;
        g_scoped[slot].draw = draw;
        hook(address, nullptr, &g_scoped[slot].original);
        OverrideScoped(slot++, address, std::make_index_sequence<kMostScoped>{});
    };
    scoped(game.hud, Draw::kHud);
    for (const auto& [address, draw] : game.scopes) scoped(address, draw);

    // The mission HUD goes to the sides of the picture, F10 has the editor to move it.
    static std::vector<std::string> keys;
    static std::vector<std::pair<const char*, Anchor>> anchors;
    for (const char* cell : {"TL", "ML", "BL", "TR", "MR", "BR"}) {
        ps2host::hud::ElementId id;
        id.context = id.object = game.hud;
        id.cell[0] = cell[0], id.cell[1] = cell[1];
        keys.push_back(id.Key());
    }
    for (const std::string& key : keys) anchors.push_back({key.c_str(), key.back() == 'L' ? Anchor::kLeft : Anchor::kRight});
    ps2host::hud::Game hud;
    hud.defaults = anchors.data();
    hud.default_count = anchors.size();
    hud.width = 512.0f;
    hud.height = 224.0f;
    ps2host::hud::SetGame(hud);

    static Placer path2, path3;
    ps2host::SetPath3Filter([] { return Current().active() || (path3.Stop(), false); },
                            [](u32* words, u32 words_count, u32) { path3.Words(words, words_count, Current(), g_scope); });
    // PATH2 is Last Raven's 2D. In the other two it only has shadows, projected already.
    ps2host::SetPath2FilterActive([] { return Current().active() || (path2.Stop(), false); });
    ps2host::SetPath2Filter([](u32* words, u32 words_count, u32 from) {
        path2.Words(words, words_count, Current(), g_game->list ? ScopeAt(from) : Scope{Draw::kFull});
    });
}

}  // namespace open_sky
