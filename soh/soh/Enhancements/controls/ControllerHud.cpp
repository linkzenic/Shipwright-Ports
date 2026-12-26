#include "ControllerHud.h"
#include "ControllerHudLayout.h"
#include "DualScreen.h"
#include "ControllerHudBindings.h"
#include "TouchHud.h"
#include "TouchHudBindings.h"
#include "soh/cvar_prefixes.h"
#include "soh/frame_interpolation.h"
#include <libultraship/bridge/consolevariablebridge.h>
#include <ship/Context.h>
#include <ship/controller/controldeck/ControlDeck.h>
#include <ship/controller/controldevice/controller/mapping/sdl/SDLAxisDirectionToButtonMapping.h>
#include <ship/controller/controldevice/controller/mapping/sdl/SDLButtonToButtonMapping.h>
#include <ship/resource/File.h>
#include <ship/resource/ResourceManager.h>
#include <ship/resource/archive/ArchiveManager.h>
#include <ship/window/Window.h>
#include <ship/window/gui/Gui.h>
#include <ship/window/gui/resource/Font.h>
#include <fast/resource/type/Texture.h>
#include <fast/resource/ResourceType.h>
#include <imgui.h>
#include <spdlog/spdlog.h>
#include <stb_image.h>
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include <imstb_truetype.h>
#include <algorithm>
#include <atomic>
#include <array>
#include <cmath>
#include <map>
#include <string>
#include <vector>

extern "C" {
#include "z64.h"
#include "functions.h"
#include "macros.h"
#include "variables.h"
int16_t OTRGetRectDimensionFromLeftEdge(float value);
int16_t OTRGetRectDimensionFromRightEdge(float value);
extern PlayState* gPlayState;
}

constexpr const char* kStyle = CVAR_SETTING("ControllerHud.Style");
constexpr const char* kLabels = CVAR_SETTING("ControllerHud.Labels");
constexpr const char* kWindLabels = CVAR_SETTING("ControllerHud.WindLabels");
constexpr const char* kPreset = CVAR_SETTING("ControllerHud.PresetBindings");
static std::array<bool, 3> sArtworkReady{};
static std::atomic<bool> sNaviRequest{ false };
static std::atomic<uint32_t> sNaviRequestTime{ 0 };
static bool sNaviRightHeld = false;
static_assert(BTN_CUP == 8 && BTN_DRIGHT == 0x100 && BTN_CRIGHT == 1 && BTN_R == 0x10);

static int SelectedStyle() {
    if (TouchHud_IsActive())
        return ControllerHud::Original;
    if (gPlayState && gPlayState->interfaceCtx.unk_1FA && !gPlayState->pauseCtx.state &&
        !gPlayState->pauseCtx.debugState)
        return ControllerHud::Original;
#if defined(__ANDROID__) || (defined(__IOS__) && !defined(__TVOS__))
    if (!CVarGetInteger(CVAR_SETTING("TouchControls.Disabled"), 0) && !TouchHud_RegularHudVisible())
        return ControllerHud::Original;
#endif
    const int style = CVarGetInteger(kStyle, ControllerHud::Original);
    return style >= ControllerHud::Original && style <= ControllerHud::WindWaker ? style : ControllerHud::Original;
}

// Modern replaces HUD artwork while retaining the selected theme's item slots.
// N64 and GameCube keep their independent control layouts.
static int ItemStyle() {
    if (TouchHud_IsActive() && CVarGetInteger(CVAR_SETTING("TouchControls.Style"), TouchHud::DefaultStyle) == 3) {
        const int style = CVarGetInteger(kStyle, ControllerHud::Original);
        return style >= ControllerHud::Original && style <= ControllerHud::WindWaker ? style : ControllerHud::Original;
    }
    return SelectedStyle();
}

static int VisualStyle() {
    return ControllerHud::VisualStyle(SelectedStyle(),
                                      gPlayState && (gPlayState->pauseCtx.state || gPlayState->pauseCtx.debugState));
}

static std::string LoadArt(const std::string& name, bool plate = false, bool blank = false) {
    const auto manager = Ship::Context::GetRawInstance()->GetResourceManager();
    const bool shoulder = name == "restoration-zr.png";
    const auto file = manager->GetArchiveManager()->LoadFile("controller-hud/" + (shoulder ? "project-restoration.png" : name));
    if (!file || !file->Buffer || file->Buffer->empty() || file->Buffer->size() > 4 * 1024 * 1024)
        return {};
    int width, height, channels;
    const auto* bytes = reinterpret_cast<const stbi_uc*>(file->Buffer->data());
    const int byteCount = static_cast<int>(file->Buffer->size());
    if (!stbi_info_from_memory(bytes, byteCount, &width, &height, &channels))
        return {};
    if ((plate || shoulder) ? (width != 2048 || height != 1024) : (width != height || width < 32 || width > 512))
        return {};
    auto* image = stbi_load_from_memory(bytes, byteCount, &width, &height, &channels, STBI_rgb_alpha);
    if (!image)
        return {};
    const int size = shoulder ? 256 : plate ? 156 : width;
    std::vector<uint8_t> pixels(size * size * 4);
    if (shoulder) {
        // Trace the original Restoration shoulder in display-space units. Each edge
        // contributes an inward distance so the bevel stays even around the corners.
        static constexpr struct { float x, y; } outline[] = {
            { 2, 3 }, { 3, 1.7f }, { 5, 1.2f }, { 9, 1.2f }, { 19, 1.5f }, { 31, 2.2f },
            { 44, 3.1f }, { 56, 4.3f }, { 69, 5.9f }, { 75, 7 }, { 81, 8 }, { 84, 9 },
            { 87.5f, 10.2f }, { 90, 11.8f }, { 92.3f, 14.2f }, { 94, 17 }, { 95.5f, 20 },
            { 97, 24 }, { 98, 28 }, { 98.5f, 33 }, { 98.3f, 35 }, { 97, 36.5f },
            { 95, 37 }, { 5, 37 }, { 3, 36.6f }, { 2, 35.2f }, { 1.6f, 33 }, { 1.6f, 5 }
        };
        struct InwardEdge { float nx, ny, offset; };
        std::array<InwardEdge, std::size(outline)> edges;
        for (size_t i = 0; i < edges.size(); ++i) {
            auto a = outline[i], b = outline[(i + 1) % edges.size()];
            const float length = std::hypot(b.x - a.x, b.y - a.y);
            const float nx = (a.y - b.y) / length, ny = (b.x - a.x) / length;
            edges[i] = { nx, ny, -(nx * a.x + ny * a.y) };
        }
        for (int x = 0; x < size; ++x) {
            const float px = (x + .5f) * 100.f / size;
            float top = 0.f;
            for (auto edge : edges)
                if (edge.ny > 0.f) top = std::max(top, -(edge.nx * px + edge.offset) / edge.ny);
            for (int y = 0; y < size; ++y) {
                const float py = (y + .5f) * 38.f / size;
                float distance = 100.f;
                for (auto edge : edges)
                    distance = std::min(distance, edge.nx * px + edge.ny * py + edge.offset);
                // Round the corners within the existing shoulder silhouette.
                constexpr float radius = 9.f;
                const float dx = std::abs(px - 50.05f) - (48.45f - radius);
                const float dy = std::abs(py - 19.1f) - (17.9f - radius);
                const float cornerDistance = radius - std::hypot(std::max(dx, 0.f), std::max(dy, 0.f)) -
                                             std::min(std::max(dx, dy), 0.f);
                distance = std::min(distance, cornerDistance);
                // Sample the face button from its transparent halo through its bright rim and
                // inner bevel. Convert distance to atlas texels using the actual HUD plate sizes.
                const float texelsPerUnit = (156.f / ControllerHud::Plate(ControllerHud::Restoration, 0).size) *
                                            ControllerHud::Plate(ControllerHud::Restoration, 3).size / 100.f;
                const float sample = std::clamp(5.f + distance * texelsPerUnit, 0.f, 76.f);
                const int row = static_cast<int>(sample);
                const float fraction = sample - row;
                const float depth = std::clamp((py - top) / std::max(1.f, 36.f - top), 0.f, 1.f);
                const float lighting = depth * depth * (3.f - 2.f * depth);
                auto* pixel = pixels.data() + 4 * (y * size + x);
                auto component = [&](int sy, int channel) { return image[4 * (sy * width + 190 + 78) + channel]; };
                for (int c = 0; c < 4; ++c) {
                    const float upper = (1 - fraction) * component(row, c) + fraction * component(row + 1, c);
                    const float lower = (1 - fraction) * component(155 - row, c) + fraction * component(154 - row, c);
                    pixel[c] = c == 3 && sample == 0.f ? 0 : static_cast<uint8_t>((1 - lighting) * upper + lighting * lower);
                }
            }
        }
    } else {
        for (int y = 0; y < size; ++y) {
            std::copy_n(image + 4 * (y * width + (plate ? 190 : 0)), size * 4, pixels.data() + y * size * 4);
            if (plate) {
                for (int x = 0; x < size; ++x) {
                    const float radius = std::hypot(x + .5f - size / 2.f, y + .5f - size / 2.f);
                    pixels[4 * (y * size + x) + 3] *= std::clamp(size / 2.f + .5f - radius, 0.f, 1.f);
                }
            }
        }
    }
    stbi_image_free(image);
    if (blank && !plate) {
        const int left = size * 22 / 100, right = size * 78 / 100;
        for (int y = size * 19 / 100; y < size * 78 / 100; ++y) {
            auto* row = pixels.data() + 4 * y * size;
            for (int x = left + 1; x < right; ++x) {
                for (int channel = 0; channel < 3; ++channel) {
                    row[4 * x + channel] =
                        (row[4 * left + channel] * (right - x) + row[4 * right + channel] * (x - left)) /
                        (right - left);
                }
            }
        }
    }
    const std::string path = "controller-hud/runtime/" + name + (blank ? "-blank" : "");
    auto init = std::make_shared<Ship::ResourceInitData>();
    init->Path = path;
    init->Type = static_cast<uint32_t>(Fast::ResourceType::Texture);
    auto texture = std::make_shared<Fast::Texture>(init);
    texture->Type = Fast::TextureType::RGBA32bpp;
    texture->Flags = TEX_FLAG_LOAD_AS_IMG;
    texture->Width = texture->Height = size;
    texture->ImageDataSize = static_cast<uint32_t>(pixels.size());
    texture->ImageData = new uint8_t[pixels.size()];
    std::copy(pixels.begin(), pixels.end(), texture->ImageData);
    manager->CacheExternalResource(path, texture);
    return "__OTR__" + path;
}

static const char* Art(int style, int slot) {
    static std::map<std::string, std::string> cache;
    const int mode = CVarGetInteger(style == ControllerHud::WindWaker ? kWindLabels : kLabels, 0);
    const bool swap = mode == 1;
    const bool blank = style == ControllerHud::WindWaker && mode >= 2;
    std::string name;
    if (style == ControllerHud::Restoration) {
        name = slot == 3 ? "restoration-zr.png" : "project-restoration.png";
    } else {
        const char* normal[] = { "wind-b.png", "wind-y.png", "wind-x.png", "wind-r.png" };
        const char* swapped[] = { "wind-a.png", "wind-x.png", "wind-y.png", "wind-r.png" };
        name = slot == 9 ? (swap ? "wind-b.png" : "wind-a.png") : (swap ? swapped[slot] : normal[slot]);
    }
    const std::string key = name + (blank ? "-blank" : "");
    auto it = cache.find(key);
    if (it == cache.end())
        it = cache.emplace(key, LoadArt(name, name == "project-restoration.png", blank)).first;
    return it->second.empty() ? nullptr : it->second.c_str();
}

static bool Ready(int style) {
    sArtworkReady[style] = style != ControllerHud::Original && Art(style, 0) && Art(style, 1) && Art(style, 2) &&
                           Art(style, 3) && Art(style, 9);
    return sArtworkReady[style];
}

static ControllerHud::Rect ScreenRect(int style, int slot, bool item) {
    const bool windDashboard = style == ControllerHud::WindWaker && DualScreen_HudTarget();
    if (windDashboard) style = ControllerHud::Restoration;
    auto rect = item ? ControllerHud::Item(style, slot) : ControllerHud::Plate(style, slot);
    if (windDashboard && !item && (slot < 4 || slot == 9)) {
        // Center WWHD's native button artwork on the shared dashboard anchors.
        const int size = ControllerHud::Plate(ControllerHud::WindWaker, slot).size;
        rect.x += (rect.size - size) / 2;
        rect.y += (rect.size - size) / 2;
        rect.size = size;
    }
    if (windDashboard && item && slot == 3) {
        // WWHD places the R item inside its shoulder plate. Ammo follows the item.
        const int insetY = ControllerHud::Item(ControllerHud::WindWaker, slot).y -
                           ControllerHud::Plate(ControllerHud::WindWaker, slot).y;
        rect.y = ControllerHud::Plate(style, slot).y + insetY;
    }
    const bool paused = gPlayState && (gPlayState->pauseCtx.state || gPlayState->pauseCtx.debugState);
    rect = ControllerHud::PausePosition(rect, style, slot, paused);
    if (style == ControllerHud::Restoration && item && slot >= 0 && slot <= 3) {
        const int smaller = std::max(1, static_cast<int>(std::round(rect.size * .81f)));
        rect.x += (rect.size - smaller) / 2;
        const auto equipped = gSaveContext.equips.buttonItems[slot];
        const bool sword = slot == 0 && ((equipped >= ITEM_SWORD_KOKIRI && equipped <= ITEM_SWORD_BGS) ||
                                         equipped == ITEM_SWORD_KNIFE);
        rect.y += (rect.size - smaller) / 2;
        if (sword) {
            ++rect.x;
            ++rect.y;
        }
        rect.size = smaller;
    }
    if (!paused && slot >= 4 && slot <= 7) {
        if (gSaveContext.isMagicAcquired)
            rect.y += style == ControllerHud::Restoration ? (gSaveContext.healthCapacity > 0xA0 ? 9 : 1) : 10;
        else if (style == ControllerHud::Restoration && gSaveContext.healthCapacity > 0xA0)
            rect.y += 5;
    }
    rect.x = !paused && slot >= 4 && slot <= 7 ? OTRGetRectDimensionFromLeftEdge(rect.x)
                                               : OTRGetRectDimensionFromRightEdge(rect.x);
    return rect;
}

constexpr const char* kCustomLabels[] = { "Default", "Hidden", "A",  "B",  "X",  "Y",  "L",  "R",  "Z",  "ZL", "ZR",
                                          "LB",      "RB",     "LT", "RT", "L1", "R1", "L2", "R2", "L3", "R3" };

static std::string LabelKey(int slot) {
    return std::string(SelectedStyle() == ControllerHud::WindWaker ? CVAR_SETTING("ControllerHud.WindLabel.")
                                                                   : CVAR_SETTING("ControllerHud.Label.")) +
           std::to_string(slot);
}

static const char* Label(int style, int slot) {
    const int mode = CVarGetInteger(style == ControllerHud::WindWaker ? kWindLabels : kLabels, 0);
    if (mode == 3)
        return "";
    if (mode == 2) {
        const int custom = CVarGetInteger(LabelKey(slot).c_str(), 0);
        if (custom == 1)
            return "";
        if (custom >= 2 && custom < int(std::size(kCustomLabels)))
            return kCustomLabels[custom];
    }
    if (slot == 3)
        return "R";
    if (slot == 9)
        return mode == 1 ? "B" : "A";
    const char* normal[] = { "B", "Y", "X" };
    const char* swapped[] = { "A", "X", "Y" };
    return mode == 1 ? swapped[slot] : normal[slot];
}

static const char* LabelArt(const char* label) {
    static std::map<std::string, std::string> cache;
    if (!label[0])
        return nullptr;
    auto found = cache.find(label);
    if (found != cache.end())
        return found->second.empty() ? nullptr : found->second.c_str();
    const auto manager = Ship::Context::GetRawInstance()->GetResourceManager();
    auto fontInit = std::make_shared<Ship::ResourceInitData>();
    fontInit->Format = RESOURCE_FORMAT_BINARY;
    fontInit->Type = RESOURCE_TYPE_FONT;
    fontInit->Path = "fonts/Montserrat-Regular.ttf";
    const auto font = std::static_pointer_cast<Ship::Font>(manager->LoadResource(fontInit->Path, false, fontInit));
    stbtt_fontinfo info{};
    if (!font || !font->Data || !stbtt_InitFont(&info, reinterpret_cast<const unsigned char*>(font->Data), 0))
        return nullptr;
    constexpr int size = 128;
    std::array<uint8_t, size * size> mask{};
    const float scale = stbtt_ScaleForPixelHeight(&info, 75.f);
    int total = 0;
    for (const char* c = label; *c; ++c) {
        int advance, bearing;
        stbtt_GetCodepointHMetrics(&info, *c, &advance, &bearing);
        total += int(advance * scale);
    }
    int pen = (size - total) / 2;
    for (const char* c = label; *c; ++c) {
        int x0, y0, x1, y1, advance, bearing;
        stbtt_GetCodepointBitmapBox(&info, *c, scale, scale, &x0, &y0, &x1, &y1);
        stbtt_GetCodepointHMetrics(&info, *c, &advance, &bearing);
        const int x = pen + x0, y = 91 + y0;
        if (x >= 0 && y >= 0 && x + x1 - x0 <= size && y + y1 - y0 <= size) {
            stbtt_MakeCodepointBitmap(&info, mask.data() + y * size + x, x1 - x0, y1 - y0, size, scale, scale, *c);
        }
        pen += int(advance * scale);
    }
    const std::string path = "controller-hud/runtime/label-" + std::string(label);
    auto init = std::make_shared<Ship::ResourceInitData>();
    init->Path = path;
    init->Type = static_cast<uint32_t>(Fast::ResourceType::Texture);
    auto texture = std::make_shared<Fast::Texture>(init);
    texture->Type = Fast::TextureType::RGBA32bpp;
    texture->Flags = TEX_FLAG_LOAD_AS_IMG;
    texture->Width = texture->Height = size;
    texture->ImageDataSize = size * size * 4;
    texture->ImageData = new uint8_t[texture->ImageDataSize]();
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const int index = y * size + x;
            int opacity = mask[index];
            for (int dy = -2; dy <= 2; ++dy) {
                for (int dx = -2; dx <= 2; ++dx) {
                    opacity = std::max<int>(
                        opacity, mask[std::clamp(y + dy, 0, size - 1) * size + std::clamp(x + dx, 0, size - 1)]);
                }
            }
            if (!opacity)
                continue;
            auto* pixel = texture->ImageData + index * 4;
            pixel[0] = pixel[1] = 255 * mask[index] / opacity;
            pixel[2] = 160 * mask[index] / opacity;
            pixel[3] = opacity;
        }
    }
    manager->CacheExternalResource(path, texture);
    return cache.emplace(label, "__OTR__" + path).first->second.c_str();
}

static void DrawMagicLayer(PlayState* play, int x, int y, int width, int r, int g, int b, int alpha, float amount,
                           bool fill) {
    static std::map<int, std::string> borders;
    const int key = width * 2 + fill;
    auto found = borders.find(key);
    if (found == borders.end()) {
        const std::string path = "controller-hud/generated/magic-layer-" + std::to_string(key);
        auto init = std::make_shared<Ship::ResourceInitData>();
        init->Path = path;
        init->Type = static_cast<uint32_t>(Fast::ResourceType::Texture);
        auto texture = std::make_shared<Fast::Texture>(init);
        texture->Type = Fast::TextureType::RGBA32bpp;
        texture->Flags = TEX_FLAG_LOAD_AS_IMG;
        texture->Width = width * 4;
        texture->Height = 32;
        texture->ImageDataSize = texture->Width * texture->Height * 4;
        texture->ImageData = new uint8_t[texture->ImageDataSize]();
        for (int py = 0; py < texture->Height; ++py) {
            for (int px = 0; px < texture->Width; ++px) {
                const float qx = std::abs((px + .5f) / 4.f - width / 2.f) - (width / 2.f - 3.f);
                const float qy = std::abs((py + .5f) / 4.f - 4.f) - 1.f;
                const float distance =
                    std::hypot(std::max(qx, 0.f), std::max(qy, 0.f)) + std::min(std::max(qx, qy), 0.f) - 3.f;
                const float coverage = std::clamp(.5f - (distance + (fill ? .8f : 0.f)) * 4.f, 0.f, 1.f);
                const float edge = std::clamp((distance + .65f) * 4.f + .5f, 0.f, 1.f);
                auto* pixel = texture->ImageData + (py * texture->Width + px) * 4;
                pixel[0] = pixel[1] = pixel[2] = fill ? 255 : static_cast<uint8_t>(24 + 231 * edge);
                pixel[3] = static_cast<uint8_t>(255 * coverage);
            }
        }
        Ship::Context::GetRawInstance()->GetResourceManager()->CacheExternalResource(path, texture);
        found = borders.emplace(key, "__OTR__" + path).first;
    }
    OPEN_DISPS(play->state.gfxCtx);
    gDPPipeSync(OVERLAY_DISP++);
    gDPSetCombineMode(OVERLAY_DISP++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);
    gDPSetPrimColor(OVERLAY_DISP++, 0, 0, r, g, b, alpha);
    gDPLoadTextureBlock(OVERLAY_DISP++, found->second.c_str(), G_IM_FMT_RGBA, G_IM_SIZ_32b, 32, 32, 0, G_TX_CLAMP,
                        G_TX_CLAMP, 0, 0, 0, 0);
    const int right = x * 4 + static_cast<int>(std::round(width * 4 * std::clamp(amount, 0.f, 1.f)));
    if (right > x * 4) {
        gSPWideTextureRectangle(OVERLAY_DISP++, x * 4, y * 4, right, (y + 6) * 4, G_TX_RENDERTILE, 0, 0,
                                (32 << 10) / width, (32 << 10) / 6);
    }
    CLOSE_DISPS(play->state.gfxCtx);
}

extern "C" void ControllerHud_DrawMagicBorder(PlayState* play, int x, int y, int width, int r, int g, int b,
                                              int alpha) {
    DrawMagicLayer(play, x, y, width, r, g, b, alpha, 1.f, false);
}

extern "C" void ControllerHud_DrawMagicFill(PlayState* play, int x, int y, int width, int r, int g, int b, int alpha,
                                            float amount) {
    DrawMagicLayer(play, x, y, width, r, g, b, alpha, amount, true);
}

static void DrawLabel(PlayState* play, int style, int slot, int alpha) {
    if (style == ControllerHud::WindWaker && CVarGetInteger(kWindLabels, 0) != 2)
        return;
    const bool occupied = slot == 9 || (slot < 4 && gSaveContext.equips.buttonItems[slot] < 0xF0);
    if (style == ControllerHud::WindWaker && !occupied && CVarGetInteger(kLabels, 0) < 2)
        return;
    const char* art = LabelArt(Label(style, slot));
    if (!art || !alpha)
        return;
    auto rect = ScreenRect(style, slot, false);
    const int size = style == ControllerHud::Restoration ? 5 : occupied ? 6 : 11;
    rect.x += style == ControllerHud::Restoration ? (slot == 3 ? 1 : (rect.size - size) / 2)
              : occupied                          ? 0
                                                  : (rect.size - size) / 2;
    rect.y += style == ControllerHud::Restoration ? -2 : occupied ? -4 : (rect.size - size) / 2;
    OPEN_DISPS(play->state.gfxCtx);
    gDPPipeSync(OVERLAY_DISP++);
    gDPSetCombineMode(OVERLAY_DISP++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);
    gDPSetPrimColor(OVERLAY_DISP++, 0, 0, 255, 255, 255, alpha);
    gDPLoadTextureBlock(OVERLAY_DISP++, art, G_IM_FMT_RGBA, G_IM_SIZ_32b, 32, 32, 0, G_TX_CLAMP, G_TX_CLAMP, 0, 0, 0,
                        0);
    gSPWideTextureRectangle(OVERLAY_DISP++, rect.x * 4, rect.y * 4, (rect.x + size) * 4, (rect.y + size) * 4,
                            G_TX_RENDERTILE, 0, 0, (32 << 10) / size, (32 << 10) / size);
    CLOSE_DISPS(play->state.gfxCtx);
}

static void DrawPlate(PlayState* play, int style, int slot, int alpha) {
    auto rect = ScreenRect(style, slot, false);
    if (style == ControllerHud::WindWaker && slot == 3)
        --rect.y;
    const int height = style == ControllerHud::Restoration && slot == 3 ? 9 : rect.size;
    const char* art = Art(style, slot);
    if (!art || !alpha)
        return;
    OPEN_DISPS(play->state.gfxCtx);
    gDPPipeSync(OVERLAY_DISP++);
    gDPSetTextureFilter(OVERLAY_DISP++, G_TF_BILERP);
    gDPSetCombineMode(OVERLAY_DISP++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);
    gDPSetPrimColor(OVERLAY_DISP++, 0, 0, 255, 255, 255, alpha);
    gDPLoadTextureBlock(OVERLAY_DISP++, art, G_IM_FMT_RGBA, G_IM_SIZ_32b, 32, 32, 0, G_TX_CLAMP, G_TX_CLAMP, 0, 0, 0,
                        0);
    gSPWideTextureRectangle(OVERLAY_DISP++, rect.x * 4, rect.y * 4, (rect.x + rect.size) * 4, (rect.y + height) * 4,
                            G_TX_RENDERTILE, 0, 0, (32 << 10) / rect.size, (32 << 10) / height);
    CLOSE_DISPS(play->state.gfxCtx);
    DrawLabel(play, style, slot, alpha);
}

extern "C" int ControllerHud_IsActive() {
    return Ready(VisualStyle());
}

extern "C" const char* ControllerHud_SlotLabel(int slot) {
    static const char* names[] = { "B", "C-left", "C-down", "C-right", "D-up", "D-down", "D-left", "D-right" };
    if (slot < 0 || slot > 7) return "";
    if (slot >= 1 && slot <= 3 && ItemStyle() != ControllerHud::Original) {
        const char* label = Label(ItemStyle(), slot);
        static const char* defaults[] = { "B", "Y", "X", "R" };
        return label[0] ? label : defaults[slot];
    }
    return names[slot];
}

extern "C" int ControllerHud_DpadEquipsEnabled() {
    const int style = CVarGetInteger(kStyle, ControllerHud::Original);
    return style == ControllerHud::Restoration || style == ControllerHud::WindWaker ||
           CVarGetInteger(CVAR_ENHANCEMENT("DpadEquips"), 0);
}

extern "C" int ControllerHud_RestorationUtilities() {
    return ItemStyle() == ControllerHud::Restoration;
}

extern "C" int ControllerHud_CompactMagicBar() {
    return DualScreen_HudTarget() || ControllerHud::CompactMagicBar(VisualStyle());
}

extern "C" int ControllerHud_ItemHidden(int slot) {
    if (ItemStyle() == ControllerHud::Original)
        return 0;
    if (ControllerHud_OcarinaSlot() < 0 || slot < 0 || slot > 7 || slot == ControllerHud_OcarinaSlot())
        return 0;
    const auto item = gSaveContext.equips.buttonItems[slot];
    return slot == 7 || item == ITEM_OCARINA_FAIRY || item == ITEM_OCARINA_TIME;
}

extern "C" int ControllerHud_OcarinaSlot() {
    return ControllerHud::OcarinaSlot(ItemStyle());
}

extern "C" int ControllerHud_MirrorItem(int slot) {
    return VisualStyle() == ControllerHud::Restoration && slot == 6;
}

extern "C" uint16_t ControllerHud_AssignableDpadButtons() {
    if (ItemStyle() == ControllerHud::WindWaker)
        return BTN_DDOWN | BTN_DLEFT;
    return ControllerHud_RestorationUtilities() ? BTN_DUP | BTN_DDOWN : BTN_DUP | BTN_DDOWN | BTN_DLEFT | BTN_DRIGHT;
}

extern "C" uint8_t ControllerHud_EffectiveItem(int slot, uint8_t original, int forUse) {
    if (!forUse && ItemStyle() == ControllerHud::Original)
        return original;
    if (ControllerHud_OcarinaSlot() < 0)
        return original;
    if (ControllerHud_ItemHidden(slot))
        return ITEM_NONE;
    if (slot == 7)
        return ITEM_NONE;
    if (slot != ControllerHud_OcarinaSlot())
        return original;
    const auto item = INV_CONTENT(ITEM_OCARINA_FAIRY);
    if (item != ITEM_OCARINA_FAIRY && item != ITEM_OCARINA_TIME)
        return ITEM_NONE;
    if (forUse && (!gPlayState || gPlayState->interfaceCtx.restrictions.ocarina != 0))
        return ITEM_NONE;
    return item;
}

static int HudSlotRect(int slot, bool item, int16_t* x, int16_t* y, int16_t* size) {
    if (slot < 0 || slot > 7) return 0;
    int style = SelectedStyle();
    if (!ControllerHud_IsActive()) {
        if (!DualScreen_HudTarget() || slot < 4 || !ControllerHud_DpadEquipsEnabled()) return 0;
        // Stage Vanilla D-pad equipment in the same capture area as Restoration.
        style = ControllerHud::Restoration;
    }
    const auto rect = ScreenRect(style, slot, item);
    *x = rect.x;
    *y = rect.y;
    *size = rect.size;
    return 1;
}

extern "C" int ControllerHud_PlateRect(int slot, int16_t* x, int16_t* y, int16_t* size) {
    return HudSlotRect(slot, false, x, y, size);
}

extern "C" int ControllerHud_ItemRect(int slot, int16_t* x, int16_t* y, int16_t* size) {
    return HudSlotRect(slot, true, x, y, size);
}

extern "C" int ControllerHud_ItemQuarterRect(int slot, int16_t* x, int16_t* y, int16_t* size) {
    if (SelectedStyle() != ControllerHud::WindWaker || slot < 0 || slot > 3 || !ControllerHud_IsActive() ||
        DualScreen_HudTarget())
        return 0;
    const auto item = gSaveContext.equips.buttonItems[slot];
    const bool sword = slot == 0 && ((item >= ITEM_SWORD_KOKIRI && item <= ITEM_SWORD_BGS) || item == ITEM_SWORD_KNIFE);
    auto rect = ControllerHud::WindItemQuarter(slot, sword);
    const bool paused = gPlayState && (gPlayState->pauseCtx.state || gPlayState->pauseCtx.debugState);
    const auto offset = ControllerHud::PausePosition({ 0, 0, 0 }, ControllerHud::WindWaker, slot, paused);
    rect.x += offset.x * 4;
    rect.y += offset.y * 4;
    *x = rect.x + OTRGetRectDimensionFromRightEdge(0) * 4;
    *y = rect.y;
    *size = rect.size;
    return 1;
}

extern "C" void ControllerHud_DrawButtons(PlayState* play) {
    const int style = VisualStyle();
    if (!Ready(style))
        return;
    const auto& interface = play->interfaceCtx;
    const int alpha[] = { interface.bAlpha, interface.cLeftAlpha, interface.cDownAlpha, interface.cRightAlpha };
    for (int slot = 0; slot < 4; ++slot)
        DrawPlate(play, style, slot, alpha[slot]);
}

static void DrawActionLabel(PlayState* play, void* texture, int slot, int alpha) {
    const int style = VisualStyle();
    if (!Ready(style))
        return;
    if (slot == 9)
        DrawPlate(play, style, slot, alpha);
    auto rect = ScreenRect(style, slot, false);
    const int height = style == ControllerHud::WindWaker ? 8 : std::max(2, rect.size / 3);
    if (style == ControllerHud::WindWaker) {
        rect.x += (rect.size - 32) / 2;
        rect.y += rect.size - 6;
        rect.size = 32;
    } else {
        rect.y += (rect.size - height) / 2;
    }
    const float scale = slot == 9 ? 1.44f : 1.f;
    const float width = rect.size * scale;
    const float labelHeight = height * scale;
    const int left = std::lround(4 * (rect.x + (rect.size - width) / 2));
    const int top = std::lround(4 * (rect.y + (height - labelHeight) / 2));
    OPEN_DISPS(play->state.gfxCtx);
    gDPPipeSync(OVERLAY_DISP++);
    gDPSetCombineMode(OVERLAY_DISP++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);
    gDPSetPrimColor(OVERLAY_DISP++, 0, 0, 255, 255, 255, alpha);
    gDPLoadTextureBlock_4b(OVERLAY_DISP++, texture, G_IM_FMT_IA, 48, 16, 0, G_TX_CLAMP, G_TX_CLAMP, 0, 0, 0, 0);
    gSPWideTextureRectangle(OVERLAY_DISP++, left, top, left + std::lround(4 * width), top + std::lround(4 * labelHeight),
                            G_TX_RENDERTILE, 0, 0, std::lround((48 << 10) / width), std::lround((16 << 10) / labelHeight));
    CLOSE_DISPS(play->state.gfxCtx);
}

extern "C" void ControllerHud_DrawAction(PlayState* play, void* texture) {
    DrawActionLabel(play, texture, 9, play->interfaceCtx.aAlpha);
}

extern "C" void ControllerHud_DrawBAction(PlayState* play, void* texture) {
    DrawActionLabel(play, texture, 0, play->interfaceCtx.bAlpha);
}

static const char* Symbol(int style, bool fairy) {
    static std::map<std::string, std::string> cache;
    const std::string name = std::to_string(style) + (fairy ? "-navi" : "-dpad");
    auto found = cache.find(name);
    if (found != cache.end())
        return found->second.empty() ? nullptr : found->second.c_str();
    const auto manager = Ship::Context::GetRawInstance()->GetResourceManager();
    auto& result = cache[name];
    const int size = fairy ? 104 : 86;
    std::vector<uint8_t> pixels(size * size * 4);
    if (fairy || style == ControllerHud::Restoration) {
        const auto file = manager->GetArchiveManager()->LoadFile("controller-hud/project-restoration.png");
        if (!file || !file->Buffer || file->Buffer->size() > 4 * 1024 * 1024)
            return nullptr;
        int width, height, channels;
        auto* image =
            stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(file->Buffer->data()),
                                  static_cast<int>(file->Buffer->size()), &width, &height, &channels, STBI_rgb_alpha);
        if (!image)
            return nullptr;
        if (width != 2048 || height != 1024) {
            stbi_image_free(image);
            return nullptr;
        }
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                const auto* source = image + 4 * ((y + (fairy ? 0 : 167)) * width + x + (fairy ? 349 : 167));
                auto* dest = pixels.data() + 4 * (y * size + x);
                std::copy_n(source, 4, dest);
                if (fairy) {
                    const int light = std::max({ source[0], source[1], source[2] });
                    dest[0] = light * 3 / 4;
                    dest[1] = light * 9 / 10;
                    dest[2] = light;
                } else if (!(source[0] >= 180 && source[1] >= 180 && source[2] >= 145)) {
                    dest[3] = 0;
                }
            }
        }
        stbi_image_free(image);
    } else {
        const auto arm = [](float across, float along) {
            constexpr float radius = .038f;
            const float x = std::abs(across) - .155f + radius;
            const float y = std::abs(along) - .455f + radius;
            return radius - std::hypot(std::max(x, 0.f), std::max(y, 0.f)) - std::min(std::max(x, y), 0.f);
        };
        const auto cross = [&](float x, float y) { return std::max(arm(x, y), arm(y, x)); };
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                const float dx = (x + .5f) / size - .5f, dy = (y + .5f) / size - .5f;
                const float edge = cross(dx, dy);
                const float coverage = std::clamp(edge * size + .5f, 0.f, 1.f);
                const float shadow = .38f * std::clamp(cross(dx - .014f, dy - .024f) * .65f * size + .5f, 0.f, 1.f);
                const bool vertical = std::abs(dy) > std::abs(dx);
                const float along = std::abs(vertical ? dy : dx), across = std::abs(vertical ? dx : dy);
                const bool inset = across < .020f && std::abs(along - .322f) < .044f;
                const int lip = cross(dx - .016f, dy - .02f) < edge ? 253 : 176;
                const int ivory = inset ? 199 : edge < .016f ? 153 : edge < .057f ? lip : 244 - int(12 * (dy + .5f));
                const float behind = shadow * (1.f - coverage), alpha = coverage + behind;
                if (!alpha)
                    continue;
                const int color = (ivory * coverage + 74 * behind) / alpha;
                auto* p = pixels.data() + 4 * (y * size + x);
                p[0] = p[1] = color;
                p[2] = color * .94f;
                p[3] = alpha * 255;
            }
        }
    }
    const std::string path = "controller-hud/runtime/" + name;
    auto init = std::make_shared<Ship::ResourceInitData>();
    init->Path = path;
    init->Type = static_cast<uint32_t>(Fast::ResourceType::Texture);
    auto texture = std::make_shared<Fast::Texture>(init);
    texture->Type = Fast::TextureType::RGBA32bpp;
    texture->Flags = TEX_FLAG_LOAD_AS_IMG;
    texture->Width = texture->Height = size;
    texture->ImageDataSize = static_cast<uint32_t>(pixels.size());
    texture->ImageData = new uint8_t[pixels.size()];
    std::copy(pixels.begin(), pixels.end(), texture->ImageData);
    manager->CacheExternalResource(path, texture);
    result = "__OTR__" + path;
    return result.c_str();
}

static int DrawSymbol(PlayState* play, const char* art, ControllerHud::Rect rect, int alpha) {
    if (!art)
        return 0;
    OPEN_DISPS(play->state.gfxCtx);
    gDPPipeSync(OVERLAY_DISP++);
    gDPSetTextureFilter(OVERLAY_DISP++, G_TF_BILERP);
    gDPSetCombineMode(OVERLAY_DISP++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);
    gDPSetPrimColor(OVERLAY_DISP++, 0, 0, 255, 255, 255, alpha);
    gDPLoadTextureBlock(OVERLAY_DISP++, art, G_IM_FMT_RGBA, G_IM_SIZ_32b, 32, 32, 0, G_TX_CLAMP, G_TX_CLAMP, 0, 0, 0,
                        0);
    gSPWideTextureRectangle(OVERLAY_DISP++, rect.x * 4, rect.y * 4, (rect.x + rect.size) * 4, (rect.y + rect.size) * 4,
                            G_TX_RENDERTILE, 0, 0, (32 << 10) / rect.size, (32 << 10) / rect.size);
    CLOSE_DISPS(play->state.gfxCtx);
    return 1;
}

extern "C" int ControllerHud_HideDpadRight() {
    const int style = SelectedStyle();
    return ControllerHud::DpadNavi(style) && sArtworkReady[style] && gPlayState &&
           gPlayState->interfaceCtx.naviCalling && !gPlayState->pauseCtx.state && !gPlayState->pauseCtx.debugState &&
           gPlayState->csCtx.state == CS_STATE_IDLE &&
           !(GET_PLAYER(gPlayState)->stateFlags2 & PLAYER_STATE2_OCARINA_PLAYING);
}

extern "C" int ControllerHud_DrawDpad(PlayState* play, int16_t alpha) {
    const int style = VisualStyle();
    if (!Ready(style))
        return 0;
    auto rect = ScreenRect(style, 4, false);
    if (style == ControllerHud::Restoration || DualScreen_HudTarget()) {
        rect.x += 3;
        rect.y += 16;
        rect.size = 8;
    } else {
        rect.x -= 1;
        rect.y += 14;
        rect.size = 19;
    }
    const int drawn = DrawSymbol(play, Symbol(style, false), rect, alpha);
    if (ControllerHud::DpadNavi(style) && !play->interfaceCtx.naviCalling) {
        auto fairy = ScreenRect(style, 7, false);
        fairy.x += (fairy.size - 12) / 2;
        fairy.y += (fairy.size - 12) / 2;
        fairy.size = 12;
        DrawSymbol(play, Symbol(style, true), fairy, alpha);
    }
    return drawn;
}

extern "C" int ControllerHud_DrawNavi(PlayState* play, int16_t alpha, void* label) {
    const int style = VisualStyle();
    if (ControllerHud::DpadNavi(style) && Ready(style) && !ControllerHud_HideDpadRight())
        return 1;
    if (!Ready(style))
        return 0;
    auto rect = ScreenRect(style, ControllerHud_HideDpadRight() ? 7 : 8, false);
    rect.x += (rect.size - 12) / 2;
    rect.y += (rect.size - 12) / 2;
    rect.size = 12;
    const int drawn = DrawSymbol(play, Symbol(style, true), rect, alpha);
    return drawn;
}

extern "C" int ControllerHud_DrawAmmo(PlayState* play, int slot, void* tens, void* ones) {
    const int style = VisualStyle();
    if (slot < 0 || slot > 7 || !Ready(style))
        return 0;
    if (slot == 7 || (style == ControllerHud::Restoration && slot == 6))
        return 1;
    auto rect = ScreenRect(style, slot, false);
    const int size = style == ControllerHud::Restoration || slot >= 4 ? 5 : 6;
    if (style == ControllerHud::Restoration) {
        rect.x += slot >= 4 ? 6 : 7;
        rect.y += slot >= 4 ? 10 : slot == 3 ? 2 : 11;
    }
    int ammoX = rect.x * 4;
    int ammoY = rect.y * 4;
    if (style == ControllerHud::WindWaker) {
        const auto item = ScreenRect(style, slot, true);
        int16_t x = item.x * 4, y = item.y * 4, side = item.size * 4;
        ControllerHud_ItemQuarterRect(slot, &x, &y, &side);
        const auto ammo = ControllerHud::WindAmmoQuarter({ x, y, side }, size);
        ammoX = ammo.x;
        ammoY = ammo.y;
    }
    OPEN_DISPS(play->state.gfxCtx);
    for (int digit = tens ? 0 : 1; digit < 2; ++digit) {
        const int x = ammoX + digit * (size - 1) * 4;
        gDPLoadTextureBlock(OVERLAY_DISP++, digit ? ones : tens, G_IM_FMT_IA, G_IM_SIZ_8b, 8, 8, 0, G_TX_CLAMP,
                            G_TX_CLAMP, 0, 0, 0, 0);
        gSPWideTextureRectangle(OVERLAY_DISP++, x, ammoY, x + size * 4, ammoY + size * 4, G_TX_RENDERTILE, 0, 0,
                                (8 << 10) / size, (8 << 10) / size);
    }
    CLOSE_DISPS(play->state.gfxCtx);
    return 1;
}

static bool MatchHudBindings() {
    return CVarGetInteger(kPreset, 0) != 0;
}

extern "C" uint32_t ControllerHud_MapButtons(uint32_t buttons) {
    const int style = ItemStyle();
    if (style == ControllerHud::Original || (!TouchHud_IsActive() && !sArtworkReady[style])) {
        sNaviRequest = false;
        sNaviRightHeld = false;
        return buttons;
    }
    if (MatchHudBindings() && CVarGetInteger("gSimulatedInputLag", 0) == 0) {
        const auto deck = Ship::Context::GetRawInstance()->GetControlDeck();
        auto gamepads = deck->GetConnectedPhysicalDeviceManager()->GetConnectedSDLGamepadsForPort(0);
        const bool swapped = CVarGetInteger(style == ControllerHud::WindWaker ? kWindLabels : kLabels, 0) == 1;
        const std::pair<SDL_GameControllerButton, uint32_t> bindings[] = {
            { SDL_CONTROLLER_BUTTON_A, swapped ? BTN_B : BTN_A },
            { SDL_CONTROLLER_BUTTON_B, swapped ? BTN_A : BTN_B },
            { SDL_CONTROLLER_BUTTON_X, swapped ? BTN_CLEFT : BTN_CDOWN },
            { SDL_CONTROLLER_BUTTON_Y, swapped ? BTN_CDOWN : BTN_CLEFT },
            { SDL_CONTROLLER_BUTTON_LEFTSHOULDER, BTN_L },
            { SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, ControllerHud::Shoulder(true, false) },
            { SDL_CONTROLLER_BUTTON_START, BTN_START },
            { SDL_CONTROLLER_BUTTON_DPAD_UP, BTN_DUP },
            { SDL_CONTROLLER_BUTTON_DPAD_DOWN, BTN_DDOWN },
            { SDL_CONTROLLER_BUTTON_DPAD_LEFT, BTN_DLEFT },
            { SDL_CONTROLLER_BUTTON_DPAD_RIGHT, BTN_DRIGHT }
        };
        auto presetGamepads = gamepads;
        for (auto it = presetGamepads.begin(); it != presetGamepads.end();) {
            auto* pad = it->second;
            const bool supported = SDL_GameControllerGetType(pad) != SDL_CONTROLLER_TYPE_VIRTUAL &&
                SDL_GameControllerHasAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) &&
                SDL_GameControllerHasAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) &&
                (SDL_GameControllerHasButton(pad, SDL_CONTROLLER_BUTTON_RIGHTSTICK) ||
                 SDL_GameControllerHasButton(pad, SDL_CONTROLLER_BUTTON_BACK)) &&
                std::all_of(std::begin(bindings), std::end(bindings), [pad](const auto& entry) {
                    return SDL_GameControllerHasButton(pad, entry.first);
                });
            if (supported) ++it;
            else it = presetGamepads.erase(it);
        }
        if (!presetGamepads.empty()) {
            static size_t reportedCount = 0;
            if (reportedCount != presetGamepads.size()) {
                reportedCount = presetGamepads.size();
                SPDLOG_INFO("Controller HUD preset applied to {} physical controller(s)", presetGamepads.size());
            }
            uint32_t mapped = ControllerHud::PreserveCustomButtons(buttons);
            if (!deck->GamepadGameInputBlocked()) {
                for (const auto& [id, pad] : presetGamepads) {
                    for (const auto& [physical, logical] : bindings)
                        if (SDL_GameControllerGetButton(pad, physical))
                            mapped |= logical;
                    const auto fairy = SDL_GameControllerHasButton(pad, SDL_CONTROLLER_BUTTON_RIGHTSTICK)
                                           ? SDL_CONTROLLER_BUTTON_RIGHTSTICK
                                           : SDL_CONTROLLER_BUTTON_BACK;
                    if (SDL_GameControllerGetButton(pad, fairy))
                        mapped |= BTN_CUP;
                    if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000)
                        mapped |= BTN_Z;
                    if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000)
                        mapped |= ControllerHud::Shoulder(true, true);
                }
            }
            for (const auto& [mask, button] : deck->GetControllerByPort(0)->GetAllButtons()) {
                for (const auto& [id, mapping] : button->GetAllButtonMappings()) {
                    const auto axis = std::dynamic_pointer_cast<Ship::SDLAxisDirectionToButtonMapping>(mapping);
                    const auto digital = std::dynamic_pointer_cast<Ship::SDLButtonToButtonMapping>(mapping);
                    if (mapping->GetPhysicalDeviceType() != Ship::SDLGamepad ||
                        (axis && axis->AxisIsStick()) || ControllerHud::PreserveCustomButtons(mask)) {
                        mapping->UpdatePad(mapped);
                    } else {
                        // Keep saved mappings only for devices that are not using the preset.
                        for (const auto& [instanceId, pad] : gamepads) {
                            if (presetGamepads.find(instanceId) != presetGamepads.end()) continue;
                            if (digital) digital->UpdatePadForDevice(mapped, pad);
                            else if (axis) axis->UpdatePadForDevice(mapped, pad);
                        }
                    }
                }
            }
            buttons = mapped;
        }
    }
    const bool paused = gPlayState && (gPlayState->pauseCtx.state || gPlayState->pauseCtx.debugState);
    const bool ocarina = gPlayState && (GET_PLAYER(gPlayState)->stateFlags2 & PLAYER_STATE2_OCARINA_PLAYING);
    const bool calling = gPlayState && gPlayState->interfaceCtx.naviCalling;
    const bool right = (buttons & BTN_DRIGHT) != 0;
    if (ControllerHud::DpadNavi(style) && calling && !ocarina && !paused && right && !sNaviRightHeld) {
        sNaviRequestTime = SDL_GetTicks();
        sNaviRequest = true;
    }
    if (paused || ocarina || !calling)
        sNaviRequest = false;
    sNaviRightHeld = right;
    return ControllerHud::NaviRoute(buttons, ControllerHud::DpadNavi(style), calling, ocarina, paused);
}

extern "C" int ControllerHud_NaviPressed() {
    return sNaviRequest.exchange(false) && static_cast<uint32_t>(SDL_GetTicks() - sNaviRequestTime.load()) < 200;
}

void DrawControllerHudOptions() {
    const char* styles[] = { "Original", "Project Restoration", "Wind Waker HD" };
    int style = std::clamp(CVarGetInteger(kStyle, 0), 0, 2);
    if (ImGui::Combo("Controller HUD", &style, styles, 3)) {
        CVarSetInteger(kStyle, style);
        Ship::Context::GetRawInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
    }
    if (!style)
        return;
    {
        const char* labels[] = { "ABXY", "BAYX", "Custom", "No letters" };
        const char* labelsKey = style == ControllerHud::WindWaker ? kWindLabels : kLabels;
        int labelsMode = std::clamp(CVarGetInteger(labelsKey, 0), 0, 3);
        if (ImGui::Combo("Button labels", &labelsMode, labels, 4)) {
            CVarSetInteger(labelsKey, labelsMode);
            Ship::Context::GetRawInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
        }
        if (labelsMode == 2) {
            const char* names[] = { "B action", "C-left item", "C-down item", "C-right item", "A action" };
            for (int index = 0; index < 5; ++index) {
                const int slot = index == 4 ? 9 : index;
                const auto key = LabelKey(slot);
                int label = std::clamp(CVarGetInteger(key.c_str(), 0), 0, int(std::size(kCustomLabels)) - 1);
                if (ImGui::Combo(names[index], &label, kCustomLabels, std::size(kCustomLabels))) {
                    CVarSetInteger(key.c_str(), label);
                    Ship::Context::GetRawInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
                }
            }
        }
    }
    bool preset = MatchHudBindings();
    if (ImGui::Checkbox("Match controller buttons to HUD", &preset)) {
        CVarSetInteger(kPreset, preset);
        Ship::Context::GetRawInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
    }
    if (preset) {
        if (CVarGetInteger("gSimulatedInputLag", 0) != 0)
            ImGui::TextWrapped("Preset bindings are inactive while simulated input lag is enabled.");
        ImGui::TextWrapped("X/Y: items; ZL: target; right-stick click: C-up/Look/Navi. "
                           "Saved stick, gyro, modifier, and manual-jump bindings remain active. "
                           "Each compatible controller uses the HUD bindings. Remotes and partial controllers keep their saved mappings.");
        ImGui::TextWrapped("R: third item; ZR: shield.");
    }
    if (style == ControllerHud::Restoration) {
        ImGui::TextWrapped("D-pad left: ocarina. Right: Navi / Look / C-up note. Up/down: assignable items. "
                           "Saved left/right items return with the Original HUD. Pause navigation is unchanged.");
    } else if (style == ControllerHud::WindWaker) {
        ImGui::TextWrapped("D-pad up: ocarina. Right: Navi / Look / C-up note. Left/down: assignable items. "
                           "Saved up/right items return with the Original HUD. Pause navigation is unchanged.");
    }
    if (!preset)
        ImGui::TextWrapped("Saved controller mappings are active. HUD letters may differ from the buttons in your input settings.");
    if (CVarGetInteger(style == ControllerHud::WindWaker ? kWindLabels : kLabels, 0) == 2)
        ImGui::TextWrapped("Custom button labels are display-only; configure custom assignments in Controller Settings.");
#if defined(__ANDROID__) || (defined(__IOS__) && !defined(__TVOS__))
#ifdef __ANDROID__
    ImGui::TextWrapped(
        "With touch controls enabled, use the bottom-right toggle to switch between the touch layout and this HUD.");
#else
    ImGui::TextWrapped("Disable Touch Controls to display this controller HUD.");
#endif
#endif
    if (!Ready(style))
        ImGui::TextWrapped("HUD artwork is missing. Original HUD is used until the support archive is updated.");
}
