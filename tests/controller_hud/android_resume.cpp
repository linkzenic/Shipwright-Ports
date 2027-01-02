#include "imgui_internal.h"
#include <cassert>
#include <string>

struct Surface {
    int width, height;
    int GetWidth() const { return width; }
    int GetHeight() const { return height; }
};

static void drawDock(const Surface* wnd) {
    ImVec2 mTemporaryWindowPos;
    ImGuiWindowFlags windowFlags = ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoTitleBar;
#define __ANDROID__
#include "dock.inc"
#undef __ANDROID__
    ImGui::End();
}

int main() {
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.IniFilename = nullptr;
    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    auto frame = [&](Surface surface, bool detach = false) {
        ImGui::GetIO().DisplaySize = ImVec2(surface.width, surface.height);
        ImGui::NewFrame();
        drawDock(&surface);
        if (detach) {
            ImGui::SetNextWindowDockID(0);
            ImGui::SetNextWindowSize(ImVec2(71, 71));
        }
        ImGui::Begin("Main Game", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize);
        ImGui::End();
        ImGui::Render();
        return ImGui::FindWindowByName("Main Game");
    };
    frame({0, 0});
    frame({1920, 1080});
    auto* game = frame({1920, 1080});
    const auto dock = game->DockId;
    assert(dock && game->Size.x == 1920);
    for (int i = 0; i < 3; ++i) {
        frame({0, 0});
        frame({0, 1080});
        assert(game->DockId == dock);
        frame({1280, 720});
        assert(game->DockId == dock && game->Size.x == 1280 && game->Size.y == 720);
    }
    frame({1280, 720}, true);
    assert(!game->DockId);
    frame({1280, 720});
    assert(game->DockId == dock && game->Size.x == 1280);
    // Simulate restarting after an earlier release persisted a detached game.
    frame({1280, 720}, true);
    const std::string layout = ImGui::SaveIniSettingsToMemory();
    ImGui::DestroyContext();
    ImGui::CreateContext();
    auto& restored = ImGui::GetIO();
    restored.IniFilename = nullptr;
    restored.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    restored.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    ImGui::LoadIniSettingsFromMemory(layout.c_str());
    game = frame({1920, 1080});
    assert(game->DockId == dock && game->Size.x == 1920 && game->Size.y == 1080);
    ImGui::DestroyContext();
}
