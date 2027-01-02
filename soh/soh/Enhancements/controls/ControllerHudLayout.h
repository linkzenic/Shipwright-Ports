#pragma once

namespace ControllerHud {
enum Style { Original, Restoration, WindWaker };
constexpr int VisualStyle(int selected, bool) {
    return selected;
}
constexpr bool CompactMagicBar(int style) {
    return style == Restoration || style == WindWaker;
}
constexpr int OcarinaSlot(int style) {
    return style == Restoration ? 6 : style == WindWaker ? 4 : -1;
}
constexpr bool DpadNavi(int style) {
    return style == Restoration || style == WindWaker;
}
struct Rect {
    int x, y, size;
};

constexpr Rect PausePosition(Rect rect, int style, int slot, bool paused) {
    if (paused && style != Original) {
        if (slot >= 4 && slot <= 7) {
            rect.x += style == Restoration ? 150 : 143;
            rect.y -= style == Restoration ? 35 : 38;
        } else {
            rect.x -= 43;
            rect.y -= style == Restoration ? 4 : 18;
        }
    }
    return rect;
}

constexpr Rect Plate(int style, int slot, bool windDashboard = false) {
    const bool wind = style == WindWaker;
    const int cx = wind ? 267 : 270;
    const int cy = wind ? 58 : 44;
    // Restoration's X and Y centers differ by 12 units on each axis.
    const int radius = wind ? 14 : 12;
    const int size = windDashboard ? 16 : 14;
    switch (slot) {
        case 0:
            return { cx - size / 2, cy + radius - size / 2, size };
        case 1:
            return { cx - radius - size / 2, cy - size / 2, size };
        case 2:
            return { cx - size / 2, cy - radius - size / 2, size };
        case 3:
            return wind ? Rect{ 279, 28, 21 } : windDashboard ? Rect{ 284, 22, 21 } : Rect{ 283, 24, 16 };
        case 4:
            return wind ? Rect{ 29, 43, 16 } : Rect{ 31, 43, 14 };
        case 5:
            return wind ? Rect{ 29, 75, 16 } : Rect{ 31, 69, 14 };
        case 6:
            return wind ? Rect{ 12, 58, 16 } : Rect{ 18, 56, 14 };
        case 7:
            return wind ? Rect{ 44, 58, 16 } : Rect{ 44, 56, 14 };
        case 8:
            return wind ? Rect{ 248, 15, 14 } : Rect{ 239, 12, 18 };
        case 9:
            return wind ? Rect{ 272, 49, 18 } : Rect{ cx + radius - size / 2, cy - size / 2, size };
        default:
            return { 0, 0, 0 };
    }
}

constexpr int PlateHeight(int style, int slot, int width) {
    return style == Restoration && slot == 3 ? 7 : width;
}

constexpr Rect Item(int style, int slot, bool windDashboard = false) {
    auto result = Plate(style, slot, windDashboard);
    if (style == Restoration) {
        if (slot == 3)
            return windDashboard ? Rect{ result.x + 1, result.y - 6, 15 } : Rect{ result.x, result.y - 6, 13 };
        return result;
    }
    if (slot >= 0 && slot < 4) {
        result.x += slot == 3 ? 0 : slot == 2 ? -3 : -7;
        result.y += slot == 3 ? 2 : slot == 2 ? -5 : -4;
        result.size = 16;
    }
    return result;
}

constexpr Rect RestorationAmmo(Rect item, int digitSize) {
    return { item.x + item.size - 2 * digitSize + 3, item.y + item.size - digitSize + 1, digitSize };
}

constexpr Rect WindItemQuarter(int slot, bool sword) {
    auto plate = Plate(WindWaker, slot);
    if (slot < 0 || slot > 3)
        return { 0, 0, 0 };
    const int centerX = sword ? 38 : slot == 3 ? 34 : slot == 2 ? 20 : 6;
    const int centerY = sword ? 48 : slot == 3 ? 42 : slot == 2 ? 12 : 18;
    return { plate.x * 4 + centerX - 32, plate.y * 4 + centerY - 32, 64 };
}

constexpr Rect WindAmmoQuarter(Rect item, int digitSize) {
    return { item.x + item.size + (3 - 2 * digitSize) * 4, item.y + item.size + (1 - digitSize) * 4, digitSize * 4 };
}
} // namespace ControllerHud
