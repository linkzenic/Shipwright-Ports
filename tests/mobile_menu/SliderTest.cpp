#include "soh/SohGui/SettingsSlider.h"
#include <cassert>

int main() {
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.DisplaySize = {800, 450};
    io.IniFilename = nullptr;
    io.ConfigMacOSXBehaviors = false; // Test a Ctrl-click without macOS mapping it to right-click.
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

    float percent = 100;
    int amount = 3;
    ImVec2 min, max;
    auto frame = [&](int select = 0) {
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize({700, 375});
        ImGui::Begin("Settings");
        ImGui::BeginChild("Detail", {600, 260});
        if (select) ImGui::SetWindowFocus();
        ImGui::Button("-");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(400);
        UIWidgets::SettingsSlider("##percent", &percent, 50.0f, 200.0f, "%.0f%%", 0, select == 1);
        min = ImGui::GetItemRectMin();
        max = ImGui::GetItemRectMax();
        assert(!ImGui::TempInputIsActive(ImGui::GetItemID()));
        UIWidgets::SettingsSlider("##volume", &amount, 0, 10, "%d", 0, select == 2);
        assert(!ImGui::TempInputIsActive(ImGui::GetItemID()));
        ImGui::EndChild();
        ImGui::End();
        ImGui::Render();
        assert(!io.WantTextInput);
    };
    auto press = [&](ImGuiKey key, int select = 0) {
        io.AddKeyEvent(key, true);
        frame(select);
        io.AddKeyEvent(key, false);
        frame();
    };
    frame();
    frame();
    press(ImGuiKey_GamepadFaceDown, 1);
    press(ImGuiKey_GamepadLStickRight);
    assert(percent > 100 && amount == 3);
    press(ImGuiKey_GamepadLStickLeft);
    assert(percent == 100);
    press(ImGuiKey_GamepadDpadLeft);
    assert(percent < 100);
    press(ImGuiKey_GamepadFaceRight);
    float stopped = percent;
    press(ImGuiKey_GamepadLStickRight);
    assert(percent == stopped);
    press(ImGuiKey_GamepadFaceDown, 2);
    press(ImGuiKey_GamepadRStickRight);
    assert(amount == 4);
    press(ImGuiKey_GamepadLStickLeft);
    assert(amount == 3);
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickRight, true, 0.9f);
    for (int i = 0; i < 60; ++i) frame();
    assert(amount == 10);
    io.AddKeyAnalogEvent(ImGuiKey_GamepadLStickRight, false, 0.0f);
    frame();
    press(ImGuiKey_GamepadFaceRight);
    io.AddKeyEvent(ImGuiMod_Ctrl, true);
    frame();
    io.AddMousePosEvent(min.x + 90, min.y + 5);
    frame();
    io.AddMouseButtonEvent(0, true);
    frame();
    io.AddMouseButtonEvent(0, false);
    io.AddKeyEvent(ImGuiMod_Ctrl, false);
    frame();
    assert(percent < stopped);
    frame();
    io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
    io.AddMousePosEvent(min.x + 25, min.y + 4);
    frame();
    io.AddMouseButtonEvent(0, true);
    frame();
    assert(percent < 80);
    io.AddMousePosEvent(max.x - 25, min.y + 4);
    frame();
    assert(percent > 170);
    io.AddMouseButtonEvent(0, false);
    frame();
    ImGui::DestroyContext();
}
