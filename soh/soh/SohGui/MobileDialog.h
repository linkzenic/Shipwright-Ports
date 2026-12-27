#pragma once

#if defined(__ANDROID__) || (defined(__IOS__) && !defined(__TVOS__))
#include "MobileMenuPalette.h"
#include <algorithm>
#include <imgui.h>
#include <imgui_internal.h>

namespace SohGui {
// ImGui uses physical pixels on Android and logical points on iOS. Scale only
// this popup, including the title bar, independently of saved desktop UI scale.
class MobileDialog {
    ImFont* font;
    float previousScale;
    MobileMenuPalette palette = MobileMenuPalette::current();

  public:
    explicit MobileDialog(ImFont* preferred, bool settings = false) : font(preferred ? preferred : ImGui::GetFont()), previousScale(font->Scale) {
        const ImVec2 area = ImGui::GetMainViewport()->WorkSize;
        const float unit = std::clamp(std::min(area.x, area.y) / 32.0f * (settings ? std::clamp(ImGui::GetIO().FontGlobalScale, 0.75f, 1.35f) : 1.0f), 16.0f, 48.0f);
        font->Scale = unit / (font->FontSize * ImGui::GetIO().FontGlobalScale);
        ImGui::PushFont(font);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(unit, unit * 0.8f));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(unit * 0.5f, unit * 0.4f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(unit * 0.6f, unit * 0.75f));
        // Keep confirmation dialogs opaque even when the settings panel is transparent.
        if (!settings) palette.top.w = palette.bottom.w = 1.f;
        ImGui::PushStyleColor(ImGuiCol_PopupBg, palette.top);
        ImGui::PushStyleColor(ImGuiCol_TitleBg, palette.top);
        ImGui::PushStyleColor(ImGuiCol_TitleBgActive, palette.top);
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(234, 244, 255, 255));
        ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(255, 255, 255, 204));
        ImGui::PushStyleColor(ImGuiCol_Button, palette.accent);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImLerp(palette.accent, ImVec4(1,1,1,1), .12f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(palette.bottom.x, palette.bottom.y, palette.bottom.z, 1.f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(palette.top.x, palette.top.y, palette.top.z, .75f));
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, palette.accent);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(0, 0, 0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, unit * 0.65f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, std::max(1.0f, unit * 0.075f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, unit * 0.45f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, std::max(1.0f, unit * 0.045f));
        if (settings) return;
        float width = std::min(area.x * 0.9f, unit * 30);
        ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0), ImVec2(width, area.y * 0.88f));
    }
    // Paint only the interior below the native title, leaving the rounded trim intact.
    void drawBackdrop() const {
        auto* window = ImGui::GetCurrentWindow();
        auto* draw = window->DrawList;
        const float inset = window->WindowBorderSize;
        const ImVec2 top(window->Pos.x + inset, window->Pos.y + window->TitleBarHeight);
        const ImVec2 bottom(window->Pos.x + window->Size.x - inset, window->Pos.y + window->Size.y - inset);
        if (palette.top.w == 0.f || bottom.y <= top.y) return;
        draw->PushClipRectFullScreen();
        const int start = draw->VtxBuffer.Size;
        draw->AddRectFilled(top, bottom, ImGui::GetColorU32(ImGuiCol_PopupBg),
                            window->WindowRounding - inset, window->TitleBarHeight > 0 ? ImDrawFlags_RoundCornersBottom : ImDrawFlags_RoundCornersAll);
        ImGui::ShadeVertsLinearColorGradientKeepAlpha(draw, start, draw->VtxBuffer.Size, top,
            ImVec2(top.x, bottom.y), ImGui::GetColorU32(palette.top), ImGui::GetColorU32(palette.bottom));
        draw->PopClipRect();
    }

    ~MobileDialog() {
        font->Scale = previousScale;
        ImGui::PopFont();
        ImGui::PopStyleVar(7);
        ImGui::PopStyleColor(11);
    }
};
} // namespace SohGui
#endif
