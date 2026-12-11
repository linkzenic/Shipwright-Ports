#pragma once
#include <cstdint>

namespace ControllerHud {
constexpr uint32_t PreserveCustomButtons(uint32_t buttons) {
    return buttons & 0xFFFF00C0u;
}
constexpr uint32_t NaviShortcut(uint32_t buttons, bool enabled, bool calling, bool ocarina, bool paused) {
    return enabled && calling && !ocarina && !paused && (buttons & 0x100) ? (buttons & ~0x100u) | 8u : buttons;
}
constexpr uint32_t Shoulder(bool wind, bool trigger) {
    return wind != trigger ? 1u : 0x10u;
}
constexpr uint32_t NaviRoute(uint32_t buttons, bool enabled, bool calling, bool ocarina, bool paused) {
    if (enabled && calling && !ocarina && !paused)
        return buttons & ~0x100u;
    return NaviShortcut(buttons, enabled, true, false, paused);
}
} // namespace ControllerHud
