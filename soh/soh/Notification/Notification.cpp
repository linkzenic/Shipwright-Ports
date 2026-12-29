
#include "Notification.h"
#include <algorithm>
#include <cmath>
#include <imgui_internal.h>
#include <libultraship/bridge/consolevariablebridge.h>
#include <ship/Context.h>
#if defined(__ANDROID__) || defined(__IOS__) || defined(__TVOS__)
#include "soh/SohGui/MobileMenuPalette.h"
#ifdef __TVOS__
#include "ios/SOHTVOSSettingsMenu.h"
#else
#include "soh/SohGui/MobileMenuPreference.h"
#endif
#endif

extern "C" {
#include "functions.h"
#include "macros.h"
#include "variables.h"
}

#include <fast/Fast3dGui.h>

namespace Notification {

static uint32_t nextId = 0;
static std::vector<Options> notifications = {};

void Window::Draw() {
    auto vp = ImGui::GetMainViewport();

    const float margin = 30.0f;
    const float padding = 10.0f;

    int position = CVarGetInteger(CVAR_SETTING("Notifications.Position"), 3);

    // Top Left
    ImVec2 basePosition;
    switch (position) {
        case 0: // Top Left
            basePosition = ImVec2(vp->Pos.x + margin, vp->Pos.y + margin);
            break;
        case 1: // Top Right
            basePosition = ImVec2(vp->Pos.x + vp->Size.x - margin, vp->Pos.y + margin);
            break;
        case 2: // Bottom Left
            basePosition = ImVec2(vp->Pos.x + margin, vp->Pos.y + vp->Size.y - margin);
            break;
        case 3: // Bottom Right
            basePosition = ImVec2(vp->Pos.x + vp->Size.x - margin, vp->Pos.y + vp->Size.y - margin);
            break;
        case 4: // Hidden
            return;
    }

    const float bgOpacity = std::clamp(CVarGetFloat(CVAR_SETTING("Notifications.BgOpacity"), 0.5f), 0.0f, 1.0f);
#if defined(__ANDROID__) || defined(__IOS__) || defined(__TVOS__)
#ifdef __TVOS__
    const bool mobileThemed = !SOHTVOSSettings_ShouldUseClassicMenu();
#else
    const bool mobileThemed = MobileMenuPreference::Enabled();
#endif
    SohGui::MobileMenuPalette mobilePalette = mobileThemed ? SohGui::MobileMenuPalette::current() : SohGui::MobileMenuPalette{};
    if (mobileThemed) {
        mobilePalette.top.w = bgOpacity;
        mobilePalette.bottom.w = bgOpacity;
    }
    ImGui::PushStyleColor(ImGuiCol_WindowBg, mobileThemed ? ImVec4(0, 0, 0, 0) : ImVec4(0, 0, 0, bgOpacity));
    ImGui::PushStyleColor(ImGuiCol_Border,
                          mobileThemed && bgOpacity > 0.0f ? ImVec4(1.0f, 1.0f, 1.0f, 0.55f * bgOpacity + 0.2f)
                                                           : ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, mobileThemed ? 10.0f : 4.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, mobileThemed && bgOpacity > 0.0f ? 1.5f : 0.0f);
#else
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, bgOpacity));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 4.0f);
#endif

    for (size_t index = 0; index < notifications.size(); ++index) {
        auto& notification = notifications[index];
        int inverseIndex = ABS(static_cast<int>(index) - (static_cast<int>(notifications.size()) - 1));

        ImGui::SetNextWindowViewport(vp->ID);
        if (notification.remainingTime < 4.0f) {
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, (notification.remainingTime - 1) / 3.0f);
        } else {
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 1.0f);
        }

        ImGui::Begin(("notification#" + std::to_string(notification.id)).c_str(), nullptr,
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing |
                         ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoTitleBar |
                         ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings);

        ImGui::SetWindowFontScale(CVarGetFloat(CVAR_SETTING("Notifications.Size"), 1.8f)); // Make this adjustable

        ImVec2 notificationPos;
        switch (position) {
            case 0: // Top Left
                notificationPos =
                    ImVec2(basePosition.x, basePosition.y + ((ImGui::GetWindowSize().y + padding) * inverseIndex));
                break;
            case 1: // Top Right
                notificationPos = ImVec2(basePosition.x - ImGui::GetWindowSize().x,
                                         basePosition.y + ((ImGui::GetWindowSize().y + padding) * inverseIndex));
                break;
            case 2: // Bottom Left
                notificationPos = ImVec2(basePosition.x,
                                         basePosition.y - ((ImGui::GetWindowSize().y + padding) * (inverseIndex + 1)));
                break;
            case 3: // Bottom Right
                notificationPos = ImVec2(basePosition.x - ImGui::GetWindowSize().x,
                                         basePosition.y - ((ImGui::GetWindowSize().y + padding) * (inverseIndex + 1)));
                break;
        }

        ImGui::SetWindowPos(notificationPos);

#if defined(__ANDROID__) || defined(__IOS__) || defined(__TVOS__)
        if (mobileThemed && bgOpacity > 0.0f) {
            auto* window = ImGui::GetCurrentWindow();
            auto* draw = window->DrawList;
            const float inset = window->WindowBorderSize;
            const ImVec2 top(window->Pos.x + inset, window->Pos.y + inset);
            const ImVec2 bottom(window->Pos.x + window->Size.x - inset, window->Pos.y + window->Size.y - inset);
            if (bottom.y > top.y && bottom.x > top.x) {
                draw->PushClipRectFullScreen();
                const int start = draw->VtxBuffer.Size;
                draw->AddRectFilled(top, bottom, ImGui::GetColorU32(mobilePalette.top),
                                    std::max(0.0f, window->WindowRounding - inset), ImDrawFlags_RoundCornersAll);
                ImGui::ShadeVertsLinearColorGradientKeepAlpha(draw, start, draw->VtxBuffer.Size, top,
                                                              ImVec2(top.x, bottom.y),
                                                              ImGui::GetColorU32(mobilePalette.top),
                                                              ImGui::GetColorU32(mobilePalette.bottom));
                draw->PopClipRect();
            }
        }
#endif

        if (notification.itemIcon != nullptr) {
            ImGui::Image(
                std::dynamic_pointer_cast<Fast::Fast3dGui>(Ship::Context::GetRawInstance()->GetWindow()->GetGui())
                    ->GetTextureByName(notification.itemIcon),
                ImVec2(24, 24));
            ImGui::SameLine();
        }
        if (!notification.prefix.empty()) {
            ImGui::TextColored(notification.prefixColor, "%s", notification.prefix.c_str());
            ImGui::SameLine();
        }
        ImVec4 msgColor = notification.messageColor;
#if defined(__ANDROID__) || defined(__IOS__) || defined(__TVOS__)
        if (mobileThemed && std::fabs(msgColor.x - 0.7f) < 1e-3f && std::fabs(msgColor.y - 0.7f) < 1e-3f &&
            std::fabs(msgColor.z - 0.7f) < 1e-3f && std::fabs(msgColor.w - 1.0f) < 1e-3f) {
            msgColor = ImVec4(0.92f, 0.96f, 1.0f, 1.0f);
        }
#endif
        ImGui::TextColored(msgColor, "%s", notification.message.c_str());
        if (!notification.suffix.empty()) {
            ImGui::SameLine();
            ImGui::TextColored(notification.suffixColor, "%s", notification.suffix.c_str());
        }

        ImGui::End();
        ImGui::PopStyleVar();
    }

#if defined(__ANDROID__) || defined(__IOS__) || defined(__TVOS__)
    ImGui::PopStyleVar(2);
#else
    ImGui::PopStyleVar();
#endif
    ImGui::PopStyleColor(2);
}

void Window::UpdateElement() {
    for (size_t index = 0; index < notifications.size(); ++index) {
        auto& notification = notifications[index];

        // decrement remainingTime
        notification.remainingTime -= ImGui::GetIO().DeltaTime;

        // remove notification if it has expired
        if (notification.remainingTime <= 0) {
            notifications.erase(notifications.begin() + index);
            --index;
        }
    }
}

void Emit(Options notification) {
    notification.id = nextId++;
    if (notification.remainingTime == 0.0f) {
        notification.remainingTime = CVarGetFloat(CVAR_SETTING("Notifications.Duration"), 10.0f);
    }
    notifications.push_back(notification);
    if (!notification.mute && !CVarGetInteger(CVAR_SETTING("Notifications.Mute"), 0)) {
        Audio_PlaySfxGeneral(NA_SE_SY_METRONOME, &gSfxDefaultPos, 4, &gSfxDefaultFreqAndVolScale,
                             &gSfxDefaultFreqAndVolScale, &gSfxDefaultReverb);
    }
}

} // namespace Notification
