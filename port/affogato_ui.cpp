#include "affogato_ui.h"

#include <cstdio>
#include <unordered_map>

#include "launcher_assets.h"

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

namespace open_sky::ui {
namespace {

// ------------------------------------------------------------------ TrueType font cache

constexpr int kMinFontPx = 8;
constexpr int kMaxFontPx = 320;

struct Glyph {
    int w = 0, h = 0;
    int xoff = 0, yoff = 0;
    float advance = 0.0f;
    std::vector<u8> bitmap;
};

struct FontBank {
    stbtt_fontinfo info[kFontCount]{};
    bool loaded[kFontCount]{};
    std::unordered_map<u64, Glyph> cache;

    void EnsureLoaded() {
        if (loaded[0]) return;
        const unsigned char* data[kFontCount] = {kFontOrbitron700, kFontOrbitron900, kFontRajdhani600,
                                                 kFontRajdhani700};
        for (int i = 0; i < kFontCount; ++i) {
            loaded[i] = stbtt_InitFont(&info[i], data[i], stbtt_GetFontOffsetForIndex(data[i], 0)) != 0;
        }
    }

    const Glyph& GetGlyph(FontId id, int px_size, int cp) {
        EnsureLoaded();
        const int sz = std::clamp(px_size, kMinFontPx, kMaxFontPx);
        const u64 key = (u64(id) << 40) | (u64(sz) << 24) | u64(cp & 0xFFFFFF);
        auto it = cache.find(key);
        if (it != cache.end()) return it->second;
        if (cache.size() >= 4096) cache.clear();

        Glyph g{};
        if (loaded[id]) {
            const float scale = stbtt_ScaleForPixelHeight(&info[id], float(sz));
            int adv = 0, lsb = 0;
            stbtt_GetCodepointHMetrics(&info[id], cp, &adv, &lsb);
            g.advance = float(adv) * scale;
            int gw = 0, gh = 0, gx = 0, gy = 0;
            unsigned char* bmp = stbtt_GetCodepointBitmap(&info[id], scale, scale, cp, &gw, &gh, &gx, &gy);
            if (bmp && gw > 0 && gh > 0) {
                g.w = gw;
                g.h = gh;
                g.xoff = gx;
                g.yoff = gy;
                g.bitmap.assign(bmp, bmp + std::size_t(gw) * std::size_t(gh));
            }
            if (bmp) stbtt_FreeBitmap(bmp, nullptr);
        }
        return cache.emplace(key, std::move(g)).first->second;
    }

    void VerticalMetrics(FontId id, int px_size, float* ascent, float* descent) {
        EnsureLoaded();
        const int sz = std::clamp(px_size, kMinFontPx, kMaxFontPx);
        if (!loaded[id]) {
            *ascent = float(sz) * 0.8f;
            *descent = -float(sz) * 0.2f;
            return;
        }
        const float scale = stbtt_ScaleForPixelHeight(&info[id], float(sz));
        int a = 0, d = 0, lg = 0;
        stbtt_GetFontVMetrics(&info[id], &a, &d, &lg);
        *ascent = float(a) * scale;
        *descent = float(d) * scale;
    }

    static int NextCodepoint(const std::string& s, std::size_t* pos) {
        const unsigned char c0 = static_cast<unsigned char>(s[*pos]);
        if (c0 < 0x80) {
            ++(*pos);
            return c0;
        }
        if ((c0 & 0xE0) == 0xC0 && *pos + 1 < s.size()) {
            const int cp = ((c0 & 0x1F) << 6) | (static_cast<unsigned char>(s[*pos + 1]) & 0x3F);
            *pos += 2;
            return cp;
        }
        if ((c0 & 0xF0) == 0xE0 && *pos + 2 < s.size()) {
            const int cp = ((c0 & 0x0F) << 12) | ((static_cast<unsigned char>(s[*pos + 1]) & 0x3F) << 6) |
                           (static_cast<unsigned char>(s[*pos + 2]) & 0x3F);
            *pos += 3;
            return cp;
        }
        ++(*pos);
        return '?';
    }

    float Measure(FontId id, int px_size, float letter_spacing, const std::string& text) {
        EnsureLoaded();
        float w = 0.0f;
        std::size_t pos = 0;
        int prev = 0;
        const float scale =
            loaded[id] ? stbtt_ScaleForPixelHeight(&info[id], float(std::clamp(px_size, kMinFontPx, kMaxFontPx))) : 0.0f;
        while (pos < text.size()) {
            const int cp = NextCodepoint(text, &pos);
            if (prev && loaded[id]) w += float(stbtt_GetCodepointKernAdvance(&info[id], prev, cp)) * scale;
            w += GetGlyph(id, px_size, cp).advance;
            if (pos < text.size()) w += letter_spacing;
            prev = cp;
        }
        return w;
    }

    std::string Truncate(FontId id, int px_size, float letter_spacing, const std::string& text, float max_w) {
        if (max_w <= 0.0f || Measure(id, px_size, letter_spacing, text) <= max_w) return text;
        const std::string ell = "...";
        const float ell_w = Measure(id, px_size, letter_spacing, ell);
        std::string out;
        std::size_t pos = 0;
        while (pos < text.size()) {
            const std::size_t start = pos;
            NextCodepoint(text, &pos);
            std::string cand = out + text.substr(start, pos - start);
            if (Measure(id, px_size, letter_spacing, cand) + ell_w > max_w) break;
            out = std::move(cand);
        }
        return out + ell;
    }

    void DrawText(Canvas& cv, FontId id, int px_size, float letter_spacing, const std::string& text, float x,
                  float baseline_y, Rgba color, float max_w = -1.0f) {
        EnsureLoaded();
        const std::string shown = max_w > 0.0f ? Truncate(id, px_size, letter_spacing, text, max_w) : text;
        const float scale =
            loaded[id] ? stbtt_ScaleForPixelHeight(&info[id], float(std::clamp(px_size, kMinFontPx, kMaxFontPx))) : 0.0f;
        float pen_x = x;
        std::size_t pos = 0;
        int prev = 0;
        while (pos < shown.size()) {
            const int cp = NextCodepoint(shown, &pos);
            if (prev && loaded[id]) pen_x += float(stbtt_GetCodepointKernAdvance(&info[id], prev, cp)) * scale;
            const Glyph& g = GetGlyph(id, px_size, cp);
            const int gx0 = int(std::round(pen_x)) + g.xoff;
            const int gy0 = int(std::round(baseline_y)) + g.yoff;
            for (int row = 0; row < g.h; ++row) {
                for (int col = 0; col < g.w; ++col) {
                    const u8 cov = g.bitmap[std::size_t(row) * std::size_t(g.w) + std::size_t(col)];
                    if (cov == 0) continue;
                    const u8 a = u8((u32(cov) * u32(color.a) + 127u) / 255u);
                    cv.Blend(gx0 + col, gy0 + row, color.r, color.g, color.b, a);
                }
            }
            pen_x += g.advance + letter_spacing;
            prev = cp;
        }
    }

};

FontBank& Fonts() {
    static FontBank bank;
    return bank;
}

struct BackdropCache {
    int w = 0, h = 0;
    std::vector<u32> pixels;
};

}  // namespace

void DrawKeycapPill(Canvas& cv, const RectF& r, const char* label, float s) {
    const float rad = std::min(r.h * 0.28f, 4.0f * s);
    const float lip = std::max(1.2f, 1.8f * s);
    auto oct = [](float x, float y, float w, float h, float c) {
        return std::array<Canvas::Pt, 8>{{
            {x + c, y},         {x + w - c, y},
            {x + w, y + c},     {x + w, y + h - c},
            {x + w - c, y + h}, {x + c, y + h},
            {x, y + h - c},     {x, y + c},
        }};
    };
    const auto base = oct(r.x, r.y, r.w, r.h, rad);
    cv.FillPolygon(base.data(), 8, kGlyphLip);
    const float face_h = std::max(4.0f, r.h - lip);
    const auto face = oct(r.x, r.y, r.w, face_h, rad);
    cv.FillPolygon(face.data(), 8, kGlyphBg);
    cv.StrokePolygon(face.data(), 8, kLine, std::max(1.0f, 1.1f * s));
    DrawTextCentered(cv, kOrbitron700, std::max(8, int(std::round(10.0f * s))), 0.5f * s, label, r.x + 2.0f * s, r.y,
                     r.w - 4.0f * s, face_h, kText);
}

// ------------------------------------------------------------------ Public Font API

float MeasureText(FontId id, int px_size, float letter_spacing, const std::string& text) {
    return Fonts().Measure(id, px_size, letter_spacing, text);
}

std::string TruncateText(FontId id, int px_size, float letter_spacing, const std::string& text, float max_w) {
    return Fonts().Truncate(id, px_size, letter_spacing, text, max_w);
}

void VerticalMetrics(FontId id, int px_size, float* ascent, float* descent) {
    Fonts().VerticalMetrics(id, px_size, ascent, descent);
}

void DrawText(Canvas& cv, FontId id, int px_size, float letter_spacing, const std::string& text, float x,
              float baseline_y, Rgba color, float max_w) {
    Fonts().DrawText(cv, id, px_size, letter_spacing, text, x, baseline_y, color, max_w);
}

void DrawTextCenteredV(Canvas& cv, FontId id, int px_size, float letter_spacing, const std::string& text, float x,
                       float y0, float bh, Rgba color, float max_w) {
    float asc = 0.0f, desc = 0.0f;
    VerticalMetrics(id, px_size, &asc, &desc);
    const float baseline = y0 + (bh + asc + desc * 0.5f) * 0.5f;
    DrawText(cv, id, px_size, letter_spacing, text, x, baseline, color, max_w);
}

void DrawTextCentered(Canvas& cv, FontId id, int px_size, float letter_spacing, const std::string& text, float x0,
                      float y0, float bw, float bh, Rgba color) {
    const std::string shown = TruncateText(id, px_size, letter_spacing, text, bw);
    const float tw = MeasureText(id, px_size, letter_spacing, shown);
    DrawTextCenteredV(cv, id, px_size, letter_spacing, shown, x0 + (bw - tw) * 0.5f, y0, bh, color);
}

void DrawTextWrapped(Canvas& cv, FontId id, int px_size, float line_h, const std::string& text, float x0, float y0,
                     float max_w, float max_h, Rgba color) {
    float asc = 0.0f, desc = 0.0f;
    VerticalMetrics(id, px_size, &asc, &desc);
    std::vector<std::string> words;
    std::size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && text[i] == ' ') ++i;
        const std::size_t start = i;
        while (i < text.size() && text[i] != ' ') ++i;
        if (i > start) words.push_back(text.substr(start, i - start));
    }
    std::string line;
    float y = y0;
    auto flush = [&] {
        if (line.empty() || y + line_h > y0 + max_h + 2.0f) return;
        DrawText(cv, id, px_size, 0.2f, line, x0, y + asc, color, max_w);
        y += line_h;
        line.clear();
    };
    for (const std::string& word : words) {
        std::string cand = line.empty() ? word : line + " " + word;
        if (!line.empty() && MeasureText(id, px_size, 0.2f, cand) > max_w) {
            flush();
            line = word;
        } else {
            line = std::move(cand);
        }
    }
    flush();
}

// ------------------------------------------------------------------ Backdrop & Tunnel

const std::vector<u32>& GetSpaceBackdrop(int w, int h) {
    static BackdropCache c;
    if (c.w == w && c.h == h && c.pixels.size() == std::size_t(w) * std::size_t(h)) return c.pixels;

    c.w = w;
    c.h = h;
    c.pixels.assign(std::size_t(w) * std::size_t(h), PackBgra(kVoid.r, kVoid.g, kVoid.b));

    const float cx = float(w) * 0.70f;
    const float cy = float(h) * 0.40f;
    const float rx = float(w) * 0.72f;
    const float ry = float(h) * 0.72f;
    const float vcx = float(w) * 0.50f;
    const float vcy = float(h) * 0.50f;
    const float vrx = float(w) * 0.55f;
    const float vry = float(h) * 0.55f;

    const float sx = float(w) / 1280.0f;
    const float sy = float(h) / 720.0f;
    const float inv_sy = 720.0f / float(std::max(1, h));

    for (int y = 0; y < h; ++y) {
        const float dy = (float(y) - cy) / ry;
        const float vdy = (float(y) - vcy) / vry;
        const int src_y = int(std::floor(float(y) * inv_sy + 1e-4f));
        const float scan = (src_y % 3 == 0) ? 0.86f : 1.0f;
        for (int x = 0; x < w; ++x) {
            const float dx = (float(x) - cx) / rx;
            const float d = std::min(1.0f, std::sqrt(dx * dx + dy * dy));
            float r, g, b;
            if (d < 0.55f) {
                const float t = d / 0.55f;
                r = kBgCenter.r + (kBgMid.r - kBgCenter.r) * t;
                g = kBgCenter.g + (kBgMid.g - kBgCenter.g) * t;
                b = kBgCenter.b + (kBgMid.b - kBgCenter.b) * t;
            } else {
                const float t = (d - 0.55f) / 0.45f;
                r = kBgMid.r + (kVoid.r - kBgMid.r) * t;
                g = kBgMid.g + (kVoid.g - kBgMid.g) * t;
                b = kBgMid.b + (kVoid.b - kBgMid.b) * t;
            }
            const float vdx = (float(x) - vcx) / vrx;
            const float vd = std::sqrt(vdx * vdx + vdy * vdy);
            float vig = 1.0f;
            if (vd > 0.72f) {
                const float vt = std::min(1.0f, (vd - 0.72f) / 0.65f);
                vig = 1.0f - vt * 0.42f;
            }
            const float mul = scan * vig;
            c.pixels[std::size_t(y) * std::size_t(w) + std::size_t(x)] =
                PackBgra(u8(std::clamp(r * mul, 0.0f, 255.0f)), u8(std::clamp(g * mul, 0.0f, 255.0f)),
                         u8(std::clamp(b * mul, 0.0f, 255.0f)));
        }
    }

    // Six radial perspective rays from the vanishing point (860, 330 in 1280x720).
    Canvas cv{w, h, &c.pixels};
    const float min_s = std::min(sx, sy);
    const float vx = 860.0f * sx;
    const float vy = 330.0f * sy;
    const Rgba ray_col = {92, 108, 214, 48};
    const Canvas::Pt rays[6] = {
        {3675.0f * sx, 1630.0f * sy},
        {860.0f * sx, 2930.0f * sy},
        {-1955.0f * sx, 1630.0f * sy},
        {-1955.0f * sx, -970.0f * sy},
        {860.0f * sx, -2270.0f * sy},
        {3675.0f * sx, -970.0f * sy},
    };
    for (const Canvas::Pt& pt : rays) cv.DrawLineAA(vx, vy, pt.x, pt.y, ray_col, std::max(1.0f, min_s));
    cv.StrokeRect(0, 0, w, h, kWinBorder, std::max(1, int(std::round(min_s))));
    return c.pixels;
}

void DrawTunnelRings(Canvas& cv, float phase) {
    const float sx = float(cv.w) / 1280.0f;
    const float sy = float(cv.h) / 720.0f;
    const float vx = 860.0f * sx;
    const float vy = 330.0f * sy;
    const float p = phase - std::floor(phase);

    // Each ring is 1.32 times the size of the one inside it, thicker and fainter, and new ones fade in at the middle.
    for (int i = 0; i < 14; ++i) {
        const float d = float(i) + p;
        const float sc = std::pow(1.32f, d);
        const float x = 43.3f * sc * sx;
        const float y = 20.0f * sc * sy;
        const float fade_in = (phase > 0.0f) ? std::min(d, 1.0f) : 1.0f;
        const float op = std::max(0.0f, 0.70f - 0.045f * d) * 0.55f * fade_in;
        if (op <= 0.005f) continue;
        const float thick = (1.0f + 0.30f * d) * std::min(sx, sy);
        const float t = std::clamp(d / 13.0f, 0.0f, 1.0f);
        const Rgba col{
            u8(60.0f + (126.0f - 60.0f) * t),
            u8(72.0f + (142.0f - 72.0f) * t),
            u8(170.0f + (255.0f - 170.0f) * t),
            u8(std::clamp(op * 255.0f, 0.0f, 255.0f)),
        };
        const Canvas::Pt hex[6] = {
            {vx + x, vy + y},
            {vx, vy + 2.0f * y},
            {vx - x, vy + y},
            {vx - x, vy - y},
            {vx, vy - 2.0f * y},
            {vx + x, vy - y},
        };
        cv.StrokePolygon(hex, 6, col, std::max(1.0f, thick));
    }
}

void DrawHeaderStrip(Canvas& cv, const std::string& title, const std::string& crumb_bold, float s) {
    const auto S = [&](float v) { return v * s; };
    const int ttl_px = std::max(14, int(std::round(S(31))));
    DrawTextCenteredV(cv, kOrbitron900, ttl_px, S(4.2f), title, S(36), S(26), S(40), kWhite);
    const float ttl_w = MeasureText(kOrbitron900, ttl_px, S(4.2f), title);

    const int crumb_px = std::max(10, int(std::round(S(15.5f))));
    const std::string c1 = "OPEN SKY / ";
    const std::string c2 = ToUpper(crumb_bold);
    const float c1_w = MeasureText(kRajdhani600, crumb_px, S(2.8f), c1);
    const float c2_w = MeasureText(kRajdhani700, crumb_px, S(2.8f), c2);
    const float crumb_x = S(1244) - (c1_w + c2_w);
    DrawTextCenteredV(cv, kRajdhani600, crumb_px, S(2.8f), c1, crumb_x, S(26), S(40), kMute);
    DrawTextCenteredV(cv, kRajdhani700, crumb_px, S(2.8f), c2, crumb_x + c1_w, S(26), S(40), kIce);

    const float bar_x = S(36) + ttl_w + S(16);
    const float bar_w = std::max(S(40), crumb_x - bar_x - S(18));
    cv.DrawRightSlantBox(bar_x, S(35), bar_w, S(22), S(14), WithAlpha(kLine, 140), WithAlpha(kLine, 38), kLine,
                         std::max(1.0f, 1.1f * s));
}

void DrawBand(Canvas& cv, const RectF& band, const std::string& text, bool bad, float s) {
    const int bdr = std::max(1, int(std::round(s)));
    cv.FillRect(int(band.x), int(band.y), int(band.w), int(band.h), kPanel2Bg);
    cv.StrokeRect(int(band.x), int(band.y), int(band.w), int(band.h), bad ? kBad : kLine, bdr);
    const int band_px = std::max(11, int(std::round(18.0f * s)));
    DrawTextCenteredV(cv, kRajdhani600, band_px, 0.5f * s, text, band.x + 18.0f * s, band.y, band.h,
                      bad ? kBadText : kText, band.w - 36.0f * s);
}


namespace {

const char* ActionText(PromptStyle style, PromptAction action) {
    const bool keyboard = style == PromptStyle::kKeyboard;
    switch (action) {
        case PromptAction::kSelect:  return keyboard ? "ENTER" : "A";
        case PromptAction::kBack:    return keyboard ? "ESC" : "B";
        case PromptAction::kBrowse:  return keyboard ? "B" : "Y";
        case PromptAction::kDefault: return keyboard ? "DEL" : "Y";
    }
    return "";
}

void DrawCircleButton(Canvas& cv, float cx, float cy, float r, Rgba rim, Rgba face, float s) {
    cv.FillCircleAA(cx, cy, r, face);
    cv.StrokeCircleAA(cx, cy, r, rim, std::max(1.0f, 1.35f * s));
}

void DrawPromptActionGlyph(Canvas& cv, const RectF& r, PromptStyle style, PromptAction action, float s) {
    if (style == PromptStyle::kKeyboard) {
        DrawKeycapPill(cv, r, ActionText(style, action), s);
        return;
    }

    const float cx = r.x + r.w * 0.5f;
    const float cy = r.y + r.h * 0.5f;
    const float rad = std::min(r.w, r.h) * 0.48f;
    const float thick = std::max(1.2f, 1.8f * s);

    if (style == PromptStyle::kXbox) {
        Rgba col{92, 224, 96, 255};
        if (action == PromptAction::kBack) col = {248, 92, 92, 255};
        else if (action != PromptAction::kSelect) col = {248, 214, 72, 255};
        DrawCircleButton(cv, cx, cy, rad, WithAlpha(col, 210), WithAlpha(kGlyphBg, 240), s);
        DrawTextCentered(cv, kOrbitron700, std::max(9, int(std::round(11.5f * s))), 0.0f,
                         ActionText(style, action), r.x, r.y, r.w, r.h, col);
        return;
    }

    // PlayStation face symbols (Cross, Circle, Triangle).
    DrawCircleButton(cv, cx, cy, rad, kLine, kGlyphBg, s);
    const float m = rad * 0.48f;
    if (action == PromptAction::kSelect) {
        const Rgba col{126, 178, 255, 255};
        cv.DrawLineAA(cx - m, cy - m, cx + m, cy + m, col, thick);
        cv.DrawLineAA(cx + m, cy - m, cx - m, cy + m, col, thick);
    } else if (action == PromptAction::kBack) {
        const Rgba col{255, 130, 146, 255};
        cv.StrokeCircleAA(cx, cy, m, col, thick);
    } else {
        const Rgba col{96, 226, 186, 255};
        const Canvas::Pt tri[3] = {
            {cx, cy - m * 1.05f},
            {cx + m * 1.08f, cy + m * 0.85f},
            {cx - m * 1.08f, cy + m * 0.85f},
        };
        cv.StrokePolygon(tri, 3, col, thick);
    }
}

}  // namespace

void DrawTabButton(Canvas& cv, const RectF& r, bool after, PromptStyle style, float s) {
    const char* const names[][2] = {{"L1", "R1"}, {"LB", "RB"}, {"Q", "E"}};
    DrawKeycapPill(cv, r, names[int(style)][after], s);
}

std::vector<RectF> DrawPromptHints(Canvas& cv, const RectF& foot, const std::vector<PromptHint>& hints,
                                   PromptStyle style, float s) {
    std::vector<RectF> rects(hints.size());
    const int hint_px = std::max(9, int(std::round(13.0f * s)));
    const int cap_px = std::max(8, int(std::round(10.0f * s)));
    const float glyph_h = 22.0f * s;
    const float label_gap = 8.0f * s;
    float right = foot.x + foot.w;
    for (int i = int(hints.size()) - 1; i >= 0; --i) {
        const PromptHint& h = hints[std::size_t(i)];
        const float gw =
            style == PromptStyle::kKeyboard
                ? std::max(28.0f * s, MeasureText(kOrbitron700, cap_px, 0.5f * s, ActionText(style, h.action)) +
                                          14.0f * s)
                : glyph_h;
        const float lw = MeasureText(kOrbitron700, hint_px, 1.4f * s, h.label);
        const float x = right - (gw + label_gap + lw);
        rects[std::size_t(i)] = {x, foot.y, gw + label_gap + lw, foot.h};
        DrawPromptActionGlyph(cv, {x, foot.y + (foot.h - glyph_h) * 0.5f, gw, glyph_h}, style, h.action, s);
        DrawTextCenteredV(cv, kOrbitron700, hint_px, 1.4f * s, h.label, x + gw + label_gap, foot.y, foot.h, kIce);
        right = x - 22.0f * s;
    }
    return rects;
}

bool WriteBmp(const std::string& path, const std::vector<u32>& pixels, u32 w, u32 h) {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const u32 bytes = w * h * 4u;
    unsigned char head[54] = {'B', 'M'};
    auto put32 = [&](int at, u32 v) {
        for (int i = 0; i < 4; ++i) head[at + i] = u8(v >> (8 * i));
    };
    put32(2, 54 + bytes);
    put32(10, 54);
    put32(14, 40);
    put32(18, w);
    put32(22, u32(-s32(h)));        // negative, as the first row is the top one
    head[26] = 1;
    head[28] = 32;
    put32(34, bytes);
    const bool ok = std::fwrite(head, 1, 54, f) == 54 && std::fwrite(pixels.data(), 4, pixels.size(), f) == pixels.size();
    return std::fclose(f) == 0 && ok;
}

}  // namespace open_sky::ui
