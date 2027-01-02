#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace QuickSelectArt {
struct Color {
    uint8_t r, g, b, a;
};

inline Color Blend(Color a, Color b, float t) {
    t = std::clamp(t, 0.f, 1.f);
    auto mix = [t](int x, int y) { return static_cast<uint8_t>(x + (y - x) * t); };
    return {mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b), mix(a.a, b.a)};
}

// Coordinates are in HUD units from the center of the texture.
inline float Rounded(float x, float y, float w, float h, float radius) {
    x = std::abs(x) - w + radius;
    y = std::abs(y) - h + radius;
    return std::sqrt(std::max(x, 0.f) * std::max(x, 0.f) + std::max(y, 0.f) * std::max(y, 0.f)) +
           std::min(std::max(x, y), 0.f) - radius;
}

constexpr Color ink{8, 20, 41, 240}, gold{255, 186, 45, 255};
constexpr Color bronze{123, 64, 16, 255}, aqua{128, 233, 229, 255};

struct Palette {
    const char* name;
    Color shadow, light, rim;
};
inline constexpr Palette palettes[] = {
    {"Blue-green", {9,17,29,239}, {44,65,76,224}, {130,161,171,255}},
    {"Forest", {6,23,19,239}, {38,91,59,224}, {150,196,143,255}},
    {"Sapphire", {8,15,42,239}, {37,69,137,224}, {138,179,242,255}},
    {"Crimson", {39,9,16,239}, {124,40,46,224}, {235,147,132,255}},
    {"Violet", {24,12,43,239}, {90,55,126,224}, {198,155,229,255}},
    {"Walnut", {31,18,12,239}, {94,63,41,224}, {201,164,117,255}},
    {"Charcoal", {12,13,16,239}, {64,66,72,224}, {167,170,179,255}},
};
constexpr int paletteCount = sizeof(palettes) / sizeof(palettes[0]);

// Key 0/1 = normal/equipped,
// 2 = fixed cursor, 3 = arrow, 4 = translucent fade behind the text.
inline Color Sample(int key, float x, float y, int palette = 0) {
    const auto& colors = palettes[palette >= 0 && palette < paletteCount ? palette : 0];
    if (key == 4) return Blend({5, 18, 32, 192}, {5, 18, 32, 0}, (std::abs(x) - 6) / 10);
    if (key == 3) {
        float arrow = 8 - x - 1.35f * std::abs(y);
        if (x < -9 || arrow < -2) return {};
        return x < -7 || arrow < 0 ? ink : Color{245, 253, 255, 255};
    }
    float edge = -Rounded(x, y, 15.9f, 15.9f, 2.6f);
    if (edge < 0) return {};
    if (key == 2) {
        if (edge > 1.65f) return {};
        return edge < .3f || edge > 1.35f ? aqua : Color{255, 255, 255, 255};
    }
    const Color outline = key || !palette ? ink : colors.shadow;
    if (edge < .5f) return outline;
    if (edge < 1) return key ? gold : Blend(colors.rim, outline, (y + 16) / 32);
    if (edge < 1.65f) return key ? bronze : outline;
    float glow = std::clamp(1.f - (x*x + (y+3)*(y+3))/390.f, 0.f, 1.f);
    return key ? Blend({114, 61, 14, 252}, {255, 197, 67, 252}, glow)
               : Blend(colors.shadow, colors.light, glow);
}
} // namespace QuickSelectArt
