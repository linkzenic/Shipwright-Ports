#pragma once

#include <atomic>
#include <imgui.h>

namespace Ship::MobileShortcuts {
enum Action : unsigned { Back = 1, PreviousTab = 2, NextTab = 4, PreviousPage = 8, NextPage = 16 };

#ifdef __ANDROID__
// Activity key events can arrive between frames or while SDL is reconnecting.
inline std::atomic<bool> accepting{false};
inline std::atomic<unsigned> pending{0};
inline bool enqueue(Action action) {
    if (!accepting.load()) return false;
    pending.fetch_or(action);
    return true;
}
inline void reset() {
    accepting = false;
    pending = 0;
}
#endif

inline unsigned read(bool allow) {
    unsigned actions = 0;
#ifdef __ANDROID__
    accepting = allow;
    actions = pending.exchange(0);
#endif
    if (!allow) return 0;
    if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) actions |= Back;
    if (ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false)) actions |= PreviousTab;
    if (ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false)) actions |= NextTab;
    if (ImGui::IsKeyPressed(ImGuiKey_GamepadL2, false)) actions |= PreviousPage;
    if (ImGui::IsKeyPressed(ImGuiKey_GamepadR2, false)) actions |= NextPage;
    return actions;
}
} // namespace Ship::MobileShortcuts
