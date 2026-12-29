#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <type_traits>
#include <imgui_internal.h>

namespace UIWidgets {
#ifdef __ANDROID__
extern "C" int TouchHud_MenuStickDirection();
#endif

// ImGui natively adjusts the slider with a D-pad. Stick keys normally
// navigate between items instead, so repeat horizontal movements while editing.
inline int SliderStickStep() {
    const bool left = ImGui::IsKeyDown(ImGuiKey_GamepadLStickLeft) || ImGui::IsKeyDown(ImGuiKey_GamepadRStickLeft);
    const bool right = ImGui::IsKeyDown(ImGuiKey_GamepadLStickRight) || ImGui::IsKeyDown(ImGuiKey_GamepadRStickRight);
    int direction = int(right) - int(left);
#ifdef __ANDROID__
    // Handhelds can expose stick motion to Android but omit it from SDL polling.
    if (!left && !right) direction = TouchHud_MenuStickDirection();
#endif
    auto* state = ImGui::GetStateStorage();
    const ImGuiID key = ImGui::GetID("##sliderStick");
    const float previous = state->GetFloat(key, 0.0f);
    const float duration = previous * direction > 0 ? std::abs(previous) : 0.0f;
    const auto& io = ImGui::GetIO();
    const float elapsed = duration + io.DeltaTime;
    state->SetFloat(key, direction * elapsed);
    if (duration == 0 || ImGui::CalcTypematicRepeatAmount(duration, elapsed, io.KeyRepeatDelay, io.KeyRepeatRate) > 0) {
        return direction;
    }
    return 0;
}

template <typename T>
inline bool SettingsSlider(const char* label, T* value, T min, T max, const char* format, ImGuiSliderFlags flags = 0,
                           bool activate = false) {
    constexpr auto type = std::is_same_v<T, float> ? ImGuiDataType_Float : ImGuiDataType_S32;
    static_assert(std::is_same_v<T, float> || std::is_same_v<T, int32_t>);
    bool changed = ImGui::SliderScalar(label, type, value, &min, &max, format, flags | ImGuiSliderFlags_NoInput);
    if (ImGui::GetItemFlags() & ImGuiItemFlags_Disabled) return changed;

    const ImGuiID id = ImGui::GetItemID();
    if (activate) {
        // Target the track itself, even when a minus button precedes it.
        ImGui::SetFocusID(id, ImGui::GetCurrentWindow());
        ImGui::ScrollToItem(ImGuiScrollFlags_KeepVisibleEdgeY);
        ImGui::ActivateItemByID(id);
    }
    // Android can classify a controller-activated slider as keyboard navigation.
    // Never apply stick changes over a finger drag or a native arrow/D-pad step.
    if (!ImGui::IsItemActive() || ImGui::GetCurrentContext()->ActiveIdSource == ImGuiInputSource_Mouse ||
        ImGui::IsKeyDown(ImGuiKey_LeftArrow) || ImGui::IsKeyDown(ImGuiKey_RightArrow) ||
        ImGui::IsKeyDown(ImGuiKey_GamepadDpadLeft) || ImGui::IsKeyDown(ImGuiKey_GamepadDpadRight)) {
        return changed;
    }
    const int direction = SliderStickStep();
    if (!direction || min >= max) return changed;

    // Match the standard slider's one-percent travel and single-step small integer ranges.
    const double step = std::max(1.0, (double(max) - min) / 100.0);
    const double delta = std::is_same_v<T, float> ? (double(max) - min) / 100.0 : std::round(step);
    const T next = static_cast<T>(std::clamp(*value + direction * delta, double(min), double(max)));
    if (next != *value) {
        *value = next;
        ImGui::MarkItemEdited(id);
        changed = true;
    }
    return changed;
}
} // namespace UIWidgets
