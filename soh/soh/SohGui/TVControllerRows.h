#pragma once
#include "TVSettingsRows.h"
#include "soh/Enhancements/RemakeMode.h"
#include "soh/Enhancements/controls/MobileGyro.h"
#include <ship/controller/controldeck/ControlDeck.h>
#include <ship/controller/controldevice/controller/Controller.h>
#include <SDL2/SDL.h>
#ifdef __TVOS__
#include <cstring>
#include <ship/window/gui/IconsFontAwesome4.h>
#endif

namespace SohTV {
static uint8_t g_selected_port = 0;
static std::function<void(const std::string& label, std::function<bool()> pollFn)> g_begin_capture;

// UIKit uses the system font, not the ImGui atlas containing SDL's Font Awesome symbols.
static std::string bindingDisplayName(std::string name) {
#ifdef __TVOS__
    if (name == ICON_FA_BARS) return "Start";
    static constexpr struct { const char* glyph; const char* label; } directions[] = {
        { ICON_FA_ARROW_UP, "Up" }, { ICON_FA_ARROW_DOWN, "Down" },
        { ICON_FA_ARROW_LEFT, "Left" }, { ICON_FA_ARROW_RIGHT, "Right" },
        { ICON_FA_MINUS, "-" }, { ICON_FA_PLUS, "+" },
    };
    for (const auto& direction : directions) {
        if (name.ends_with(direction.glyph)) {
            name.replace(name.size() - std::strlen(direction.glyph), std::string::npos, direction.label);
            break;
        }
    }
#endif
    return name;
}

// Native Controller Bindings Editor (replaces the desktop ImGui "Configure Controller" popup completely!)
static std::string describeMappings(const std::vector<std::string>& names) {
    if (names.empty()) return "Unbound";
    std::string out;
    for (size_t i = 0; i < names.size(); ++i) {
        if (i > 0) out += "  /  ";
        out += names[i];
    }
    return out;
}

static std::vector<RowItem> buildControllerBindingsRows() {
    std::vector<RowItem> out;
    auto ctx = Ship::Context::GetRawInstance();
    auto deck = ctx ? ctx->GetControlDeck() : nullptr;
    const bool debugMode = CVarGetInteger(CVAR_DEVELOPER_TOOLS("DebugEnabled"), 0) != 0;
    const uint8_t maxPorts = debugMode ? 4 : 2;
    if (g_selected_port >= maxPorts) g_selected_port = 0;
    const uint8_t port = g_selected_port;

    RowItem portRow;
    portRow.key = "native/input/port";
    portRow.group = "ACTIVE PORT";
    portRow.title = "Controller Port";
    portRow.kind = RowKind::ComboChoice;
    portRow.choiceKeys = { 0, 1 };
    portRow.choiceLabels = { "Port 1 (Link)", "Port 2 (Ivan)" };
    if (debugMode) {
        portRow.choiceKeys.push_back(2);
        portRow.choiceLabels.push_back("Port 3 (Debug)");
        portRow.choiceKeys.push_back(3);
        portRow.choiceLabels.push_back("Port 4 (Debug)");
    }
    portRow.selectedChoiceIndex = port;
    portRow.subtitle = portRow.choiceLabels[port];
    portRow.tooltip = "Select which controller port's bindings you want to view or edit.";
    portRow.symbol = "gamecontroller";
    portRow.onChoose = [](int idx) { g_selected_port = static_cast<uint8_t>(std::max(0, idx)); };
    out.push_back(std::move(portRow));

    auto ctrl = deck ? deck->GetControllerByPort(port) : nullptr;
    if (!ctrl) {
        RowItem err;
        err.key = "native/input/noctrl";
        err.group = "BINDINGS";
        err.title = "Controller Port Unavailable";
        err.kind = RowKind::Info;
        err.subtitle = "Connect a controller and reopen Settings";
        err.symbol = "gamecontroller";
        out.push_back(std::move(err));
        return out;
    }

    auto addButtonRow = [&](const char* group, const char* label, CONTROLLERBUTTONS_T bitmask) {
        auto btn = ctrl->GetButtonByBitmask(bitmask);
        if (!btn) return;

        auto mappingsMap = btn->GetAllButtonMappings();
        std::vector<std::pair<std::string, std::string>> entries;
        for (const auto& [id, m] : mappingsMap) {
            if (!m) continue;
            // Skip desktop keyboard/mouse defaults on Apple TV so only gamepad bindings clutter the list
            if (m->GetPhysicalDeviceType() == Ship::PhysicalDeviceType::Keyboard ||
                m->GetPhysicalDeviceType() == Ship::PhysicalDeviceType::Mouse) {
                continue;
            }
            std::string name = bindingDisplayName(m->GetPhysicalInputName());
            if (name.empty()) name = "Gamepad Input";
            entries.emplace_back(id, name);
        }
        std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.second < b.second; });

        std::vector<std::string> names;
        for (const auto& e : entries) names.push_back(e.second);

        RowItem r;
        r.key = "native/bind/btn/" + std::to_string(port) + "/" + std::to_string(static_cast<uint64_t>(bitmask));
        r.group = group;
        r.title = label;
        r.kind = RowKind::ActionList;
        r.subtitle = describeMappings(names);
        r.tooltip = "Current binding for " + std::string(label) + ": " + r.subtitle +
                    "\n\nPress A or Right to rebind by pressing any button, trigger, or stick direction on your controller.";
        r.symbol = "gamecontroller";

        std::string titleStr = label;
        if (entries.empty()) {
            r.actionOptions.push_back({
                "Bind Input (Press Any Controller Button)", false, true, false, "", "", "",
                [btn, bitmask, titleStr]() {
                    if (g_begin_capture) {
                        g_begin_capture(titleStr, [btn, bitmask]() {
                            return btn->AddOrEditButtonMappingFromRawPress(bitmask, "");
                        });
                    }
                }
            });
        } else {
            std::string firstId = entries[0].first;
            r.actionOptions.push_back({
                "Rebind (Replace \"" + entries[0].second + "\")", false, true, false, "", "", "",
                [btn, bitmask, firstId, titleStr]() {
                    if (g_begin_capture) {
                        g_begin_capture(titleStr, [btn, bitmask, firstId]() {
                            return btn->AddOrEditButtonMappingFromRawPress(bitmask, firstId);
                        });
                    }
                }
            });
            r.actionOptions.push_back({
                "Add Additional Binding", false, true, false, "", "", "",
                [btn, bitmask, titleStr]() {
                    if (g_begin_capture) {
                        g_begin_capture(titleStr, [btn, bitmask]() {
                            return btn->AddOrEditButtonMappingFromRawPress(bitmask, "");
                        });
                    }
                }
            });
            for (const auto& [id, name] : entries) {
                r.actionOptions.push_back({
                    "Remove \"" + name + "\"", true, true, false, "", "", "",
                    [btn, id]() {
                        btn->ClearButtonMapping(id);
                        btn->SaveButtonMappingIdsToConfig();
                        saveCVars();
                    }
                });
            }
            if (entries.size() > 1) {
                r.actionOptions.push_back({
                    "Clear All Bindings for " + titleStr, true, true, false, "", "", "",
                    [btn]() {
                        btn->ClearAllButtonMappingsForDeviceType(Ship::PhysicalDeviceType::SDLGamepad);
                        btn->SaveButtonMappingIdsToConfig();
                        saveCVars();
                    }
                });
            }
        }
        out.push_back(std::move(r));
    };

    auto addStickDirRow = [&](const char* group, const char* label, Ship::StickIndex stickIdx, Ship::Direction dir) {
        auto stick = (stickIdx == Ship::LEFT_STICK) ? ctrl->GetLeftStick() : ctrl->GetRightStick();
        if (!stick) return;

        auto mappingsMap = stick->GetAllAxisDirectionMappingByDirection(dir);
        std::vector<std::pair<std::string, std::string>> entries;
        for (const auto& [id, m] : mappingsMap) {
            if (!m) continue;
            if (m->GetPhysicalDeviceType() == Ship::PhysicalDeviceType::Keyboard ||
                m->GetPhysicalDeviceType() == Ship::PhysicalDeviceType::Mouse) {
                continue;
            }
            std::string name = bindingDisplayName(m->GetPhysicalInputName());
            if (name.empty()) name = "Stick / Button";
            entries.emplace_back(id, name);
        }
        std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.second < b.second; });

        std::vector<std::string> names;
        for (const auto& e : entries) names.push_back(e.second);

        RowItem r;
        r.key = "native/bind/stick/" + std::to_string(port) + "/" + std::to_string((int)stickIdx) + "/" + std::to_string((int)dir);
        r.group = group;
        r.title = label;
        r.kind = RowKind::ActionList;
        r.subtitle = describeMappings(names);
        r.tooltip = "Current binding for " + std::string(label) + ": " + r.subtitle +
                    "\n\nPress A or Right to push a stick direction or press a button on your controller.";
        r.symbol = "gamecontroller";

        std::string titleStr = label;
        if (entries.empty()) {
            r.actionOptions.push_back({
                "Bind Direction (Move Stick or Press Button)", false, true, false, "", "", "",
                [stick, dir, titleStr]() {
                    if (g_begin_capture) {
                        g_begin_capture(titleStr, [stick, dir]() {
                            return stick->AddOrEditAxisDirectionMappingFromRawPress(dir, "");
                        });
                    }
                }
            });
        } else {
            std::string firstId = entries[0].first;
            r.actionOptions.push_back({
                "Rebind (Replace \"" + entries[0].second + "\")", false, true, false, "", "", "",
                [stick, dir, firstId, titleStr]() {
                    if (g_begin_capture) {
                        g_begin_capture(titleStr, [stick, dir, firstId]() {
                            return stick->AddOrEditAxisDirectionMappingFromRawPress(dir, firstId);
                        });
                    }
                }
            });
            r.actionOptions.push_back({
                "Add Additional Binding", false, true, false, "", "", "",
                [stick, dir, titleStr]() {
                    if (g_begin_capture) {
                        g_begin_capture(titleStr, [stick, dir]() {
                            return stick->AddOrEditAxisDirectionMappingFromRawPress(dir, "");
                        });
                    }
                }
            });
            for (const auto& [id, name] : entries) {
                r.actionOptions.push_back({
                    "Remove \"" + name + "\"", true, true, false, "", "", "",
                    [stick, dir, id]() {
                        stick->ClearAxisDirectionMapping(dir, id);
                        stick->SaveAxisDirectionMappingIdsToConfig();
                        saveCVars();
                    }
                });
            }
        }
        out.push_back(std::move(r));
    };

    // Main N64 buttons
    addButtonRow("N64 BUTTONS", "A", BTN_A);
    addButtonRow("N64 BUTTONS", "B", BTN_B);
    addButtonRow("N64 BUTTONS", "Start", BTN_START);
    addButtonRow("N64 BUTTONS", "Z", BTN_Z);
    addButtonRow("N64 BUTTONS", "L", BTN_L);
    addButtonRow("N64 BUTTONS", "R", BTN_R);
    addButtonRow("N64 BUTTONS", "C-Up", BTN_CUP);
    addButtonRow("N64 BUTTONS", "C-Down", BTN_CDOWN);
    addButtonRow("N64 BUTTONS", "C-Left", BTN_CLEFT);
    addButtonRow("N64 BUTTONS", "C-Right", BTN_CRIGHT);

    // D-Pad
    addButtonRow("D-PAD", "D-Pad Up", BTN_DUP);
    addButtonRow("D-PAD", "D-Pad Down", BTN_DDOWN);
    addButtonRow("D-PAD", "D-Pad Left", BTN_DLEFT);
    addButtonRow("D-PAD", "D-Pad Right", BTN_DRIGHT);

    // Analog Sticks
    addStickDirRow("LEFT ANALOG STICK", "Left Stick Up", Ship::LEFT_STICK, Ship::UP);
    addStickDirRow("LEFT ANALOG STICK", "Left Stick Down", Ship::LEFT_STICK, Ship::DOWN);
    addStickDirRow("LEFT ANALOG STICK", "Left Stick Left", Ship::LEFT_STICK, Ship::LEFT);
    addStickDirRow("LEFT ANALOG STICK", "Left Stick Right", Ship::LEFT_STICK, Ship::RIGHT);

    if (port == 0) {
        addStickDirRow("RIGHT STICK (CAMERA)", "Right Stick Up", Ship::RIGHT_STICK, Ship::UP);
        addStickDirRow("RIGHT STICK (CAMERA)", "Right Stick Down", Ship::RIGHT_STICK, Ship::DOWN);
        addStickDirRow("RIGHT STICK (CAMERA)", "Right Stick Left", Ship::RIGHT_STICK, Ship::LEFT);
        addStickDirRow("RIGHT STICK (CAMERA)", "Right Stick Right", Ship::RIGHT_STICK, Ship::RIGHT);

        // Modifiers & Custom Ocarina
        addButtonRow("MODIFIERS & EXTRAS", "Modifier 1", BTN_CUSTOM_MODIFIER1);
        addButtonRow("MODIFIERS & EXTRAS", "Modifier 2", BTN_CUSTOM_MODIFIER2);
        addButtonRow("MODIFIERS & EXTRAS", "Manual Jump", BTN_CUSTOM_JUMP);
        addButtonRow("CUSTOM OCARINA", "Ocarina Note D4", BTN_CUSTOM_OCARINA_NOTE_D4);
        addButtonRow("CUSTOM OCARINA", "Ocarina Note F4", BTN_CUSTOM_OCARINA_NOTE_F4);
        addButtonRow("CUSTOM OCARINA", "Ocarina Note A4", BTN_CUSTOM_OCARINA_NOTE_A4);
        addButtonRow("CUSTOM OCARINA", "Ocarina Note B4", BTN_CUSTOM_OCARINA_NOTE_B4);
        addButtonRow("CUSTOM OCARINA", "Ocarina Note D5", BTN_CUSTOM_OCARINA_NOTE_D5);
        addButtonRow("CUSTOM OCARINA", "Disable Ocarina Songs", BTN_CUSTOM_OCARINA_DISABLE_SONGS);
        addButtonRow("CUSTOM OCARINA", "Ocarina Pitch Up", BTN_CUSTOM_OCARINA_PITCH_UP);
        addButtonRow("CUSTOM OCARINA", "Ocarina Pitch Down", BTN_CUSTOM_OCARINA_PITCH_DOWN);
    }

    // Port management actions
    RowItem resetDef;
    resetDef.key = "native/bind/reset_defaults/" + std::to_string(port);
    resetDef.group = "RESET & DEVICES";
    resetDef.title = "Reset Gamepad Bindings to Defaults";
    resetDef.kind = RowKind::Action;
    resetDef.subtitle = "Restores standard gamepad layout for Port " + std::to_string(port + 1);
    resetDef.tooltip = "Clears custom gamepad bindings on Port " + std::to_string(port + 1) + " and restores Ship of Harkinian's default controller layout.";
    resetDef.symbol = "arrow.counterclockwise";
    resetDef.requiresConfirm = true;
    resetDef.confirmTitle = "Reset Port " + std::to_string(port + 1) + " to Defaults?";
    resetDef.confirmBody = "This replaces all gamepad button, stick, and rumble bindings on Port " + std::to_string(port + 1) + " with the default controller layout.";
    resetDef.confirmButton = "Reset Defaults";
    resetDef.onAction = [ctrl]() {
        ctrl->ClearAllMappingsForDeviceType(Ship::PhysicalDeviceType::SDLGamepad);
        ctrl->AddDefaultMappings(Ship::PhysicalDeviceType::SDLGamepad);
        saveCVars();
    };
    out.push_back(std::move(resetDef));

    RowItem clearAll;
    clearAll.key = "native/bind/clear_all/" + std::to_string(port);
    clearAll.group = "RESET & DEVICES";
    clearAll.title = "Clear All Bindings for Port " + std::to_string(port + 1);
    clearAll.kind = RowKind::Action;
    clearAll.subtitle = "Unbinds every button and stick on this port";
    clearAll.tooltip = "Removes all button and stick mappings on Port " + std::to_string(port + 1) + ". You can still navigate this menu and rebind or restore defaults at any time.";
    clearAll.symbol = "trash";
    clearAll.requiresConfirm = true;
    clearAll.confirmTitle = "Clear All Bindings on Port " + std::to_string(port + 1) + "?";
    clearAll.confirmBody = "All button, stick, rumble, and gyro mappings for Port " + std::to_string(port + 1) + " will be cleared.";
    clearAll.confirmButton = "Clear All";
    clearAll.onAction = [ctrl]() {
        ctrl->ClearAllMappings();
        saveCVars();
    };
    out.push_back(std::move(clearAll));

#ifdef __TVOS__
    RowItem clearDevices;
    clearDevices.key = "native/bind/clear_devices";
    clearDevices.group = "RESET & DEVICES";
    clearDevices.title = "Reset All Controller Devices & Config";
    clearDevices.kind = RowKind::Action;
    clearDevices.subtitle = "Re-detects all connected controllers";
    clearDevices.tooltip = "Erases the entire controllers configuration block across all ports and re-initializes connected controllers with fresh defaults.";
    clearDevices.symbol = "arrow.counterclockwise";
    clearDevices.requiresConfirm = true;
    clearDevices.confirmTitle = "Reset All Controller Config?";
    clearDevices.confirmBody = "This completely erases all controller bindings and registered devices across every port and re-initializes defaults.";
    clearDevices.confirmButton = "Reset Config";
    clearDevices.onAction = []() {
        auto c = Ship::Context::GetRawInstance();
        if (c) {
            c->GetConsoleVariables()->ClearBlock(CVAR_PREFIX_SETTING ".Controllers");
            uint8_t bits = 0;
            c->GetControlDeck()->Init(&bits);
            saveCVars();
        }
    };
    out.push_back(std::move(clearDevices));
#endif

    return out;
}

// Native Sticks, Camera, Rumble & Gyro sub-tab (zero popups, no desktop mouse options!)
static std::vector<RowItem> buildSticksAndGyroRows() {
    std::vector<RowItem> out;

    auto addBoolCvar = [&](const char* key, const char* grp, const char* title, const char* cvar, bool defVal, const char* tip, const char* sym) {
        bool cur = CVarGetInteger(cvar, defVal ? 1 : 0) != 0;
        RowItem r;
        r.key = key;
        r.group = grp;
        r.title = title;
        r.kind = RowKind::BoolToggle;
        r.boolValue = cur;
        r.subtitle = cur ? "On" : "Off";
        r.tooltip = tip;
        r.symbol = sym;
        r.onToggle = [cvar](bool on) {
            CVarSetInteger(cvar, on ? 1 : 0);
            ShipInit::Init(cvar);
            saveCVars();
        };
        out.push_back(std::move(r));
    };

    // Camera & gameplay control options (from SohInputEditorWindow, without Mouse controls)
    const bool remake = RemakeMode_Active();
    addBoolCvar("native/ctrl/freelook", "CAMERA & GAMEPLAY", "Free Look Camera",
                remake ? CVAR_REMAKE_CAMERA : CVAR_SETTING("FreeLook.Enabled"), remake,
                "Enables free look camera control on the right stick. Works seamlessly with Controller HUD presets or custom right-stick camera bindings.",
                "video");
    addBoolCvar("native/ctrl/dpad_pause", "CAMERA & GAMEPLAY", "D-Pad Support on Pause Screen", CVAR_SETTING("DPadOnPause"), false,
                "Navigate the pause screen with the D-Pad. If used with D-Pad as Equip Items, hold C-Up to equip instead of navigate.",
                "gamecontroller");
    addBoolCvar("native/ctrl/dpad_text", "CAMERA & GAMEPLAY", "D-Pad Support in Text Boxes", CVAR_SETTING("DpadInText"), false,
                "Navigate choices in text boxes, shops, and file select / name entry screens with the D-Pad.",
                "gamecontroller");
    addBoolCvar("native/ctrl/dpad_oca", "CAMERA & GAMEPLAY", "D-Pad Ocarina Playback", CVAR_SETTING("CustomOcarina.Dpad"), false,
                "Play Ocarina notes using the D-Pad.", "gamecontroller");
    addBoolCvar("native/ctrl/rstick_oca", "CAMERA & GAMEPLAY", "Right Stick Ocarina Playback", CVAR_SETTING("CustomOcarina.RightStick"), false,
                "Play Ocarina notes using the Right Analog Stick.", "gamecontroller");

    auto ctx = Ship::Context::GetRawInstance();
    auto deck = ctx ? ctx->GetControlDeck() : nullptr;
    const uint8_t port = g_selected_port;
    auto ctrl = deck ? deck->GetControllerByPort(port) : nullptr;
    if (!ctrl) return out;

    auto addStickTuning = [&](const char* grp, const char* prefix, std::shared_ptr<Ship::ControllerStick> stick) {
        if (!stick) return;
        std::string pfx = prefix;

        RowItem sens;
        sens.key = "native/stick/" + pfx + "/sens";
        sens.group = grp;
        sens.title = pfx + " Sensitivity";
        sens.kind = RowKind::IntSlider;
        sens.intValue = stick->GetSensitivityPercentage();
        sens.intMin = 0;
        sens.intMax = 200;
        sens.intStep = 5;
        sens.intDefault = DEFAULT_STICK_SENSITIVITY_PERCENTAGE;
        sens.intFormatter = [](int32_t v) { return std::to_string(v) + "%"; };
        sens.subtitle = sens.intFormatter(sens.intValue);
        sens.tooltip = "Adjusts " + pfx + " range multiplier (100% is standard N64 range).";
        sens.symbol = "gamecontroller";
        sens.onSetInt = [stick](int32_t v) {
            stick->SetSensitivity(static_cast<uint8_t>(std::clamp(v, 0, 200)));
            saveCVars();
        };
        out.push_back(std::move(sens));

        RowItem dz;
        dz.key = "native/stick/" + pfx + "/dz";
        dz.group = grp;
        dz.title = pfx + " Deadzone";
        dz.kind = RowKind::IntSlider;
        dz.intValue = stick->GetDeadzonePercentage();
        dz.intMin = 0;
        dz.intMax = 100;
        dz.intStep = 2;
        dz.intDefault = DEFAULT_STICK_DEADZONE_PERCENTAGE;
        dz.intFormatter = [](int32_t v) { return std::to_string(v) + "%"; };
        dz.subtitle = dz.intFormatter(dz.intValue);
        dz.tooltip = "Ignores small unintentional stick drift near center (default 20%).";
        dz.symbol = "gamecontroller";
        dz.onSetInt = [stick](int32_t v) {
            stick->SetDeadzone(static_cast<uint8_t>(std::clamp(v, 0, 100)));
            saveCVars();
        };
        out.push_back(std::move(dz));

        RowItem notch;
        notch.key = "native/stick/" + pfx + "/notch";
        notch.group = grp;
        notch.title = pfx + " Notch Snap Angle";
        notch.kind = RowKind::IntSlider;
        notch.intValue = stick->GetNotchSnapAngle();
        notch.intMin = 0;
        notch.intMax = 45;
        notch.intStep = 1;
        notch.intDefault = DEFAULT_NOTCH_SNAP_ANGLE;
        notch.intFormatter = [](int32_t v) { return v == 0 ? std::string("Off (0°)") : (std::to_string(v) + "°"); };
        notch.subtitle = notch.intFormatter(notch.intValue);
        notch.tooltip = "Snaps outer stick directions toward the 8 N64 octagonal gate notches when within this angle.";
        notch.symbol = "gamecontroller";
        notch.onSetInt = [stick](int32_t v) {
            stick->SetNotchSnapAngle(static_cast<uint8_t>(std::clamp(v, 0, 45)));
            saveCVars();
        };
        out.push_back(std::move(notch));
    };

    addStickTuning("LEFT ANALOG STICK", "Left Stick", ctrl->GetLeftStick());
    if (port == 0) {
        addStickTuning("RIGHT STICK (CAMERA)", "Right Stick", ctrl->GetRightStick());
    }

    // Rumble
    if (auto rumble = ctrl->GetRumble()) {
        auto rMap = rumble->GetAllRumbleMappings();
        std::shared_ptr<Ship::ControllerRumbleMapping> activeRumble = nullptr;
        for (const auto& [id, m] : rMap) {
            if (m) { activeRumble = m; break; }
        }
        if (activeRumble) {
            RowItem lowR;
            lowR.key = "native/rumble/low";
            lowR.group = "RUMBLE";
            lowR.title = "Low-Frequency Rumble";
            lowR.kind = RowKind::IntSlider;
            lowR.intValue = activeRumble->GetLowFrequencyIntensityPercentage();
            lowR.intMin = 0;
            lowR.intMax = 100;
            lowR.intStep = 5;
            lowR.intDefault = DEFAULT_LOW_FREQUENCY_RUMBLE_PERCENTAGE;
            lowR.intFormatter = [](int32_t v) { return std::to_string(v) + "%"; };
            lowR.subtitle = lowR.intFormatter(lowR.intValue);
            lowR.tooltip = "Strength of deep rumble motors (0% disables low-frequency rumble).";
            lowR.symbol = "gamecontroller";
            lowR.onSetInt = [activeRumble](int32_t v) {
                activeRumble->SetLowFrequencyIntensity(static_cast<uint8_t>(std::clamp(v, 0, 100)));
                activeRumble->SaveToConfig();
                saveCVars();
            };
            out.push_back(std::move(lowR));

            RowItem highR;
            highR.key = "native/rumble/high";
            highR.group = "RUMBLE";
            highR.title = "High-Frequency Rumble";
            highR.kind = RowKind::IntSlider;
            highR.intValue = activeRumble->GetHighFrequencyIntensityPercentage();
            highR.intMin = 0;
            highR.intMax = 100;
            highR.intStep = 5;
            highR.intDefault = DEFAULT_HIGH_FREQUENCY_RUMBLE_PERCENTAGE;
            highR.intFormatter = [](int32_t v) { return std::to_string(v) + "%"; };
            highR.subtitle = highR.intFormatter(highR.intValue);
            highR.tooltip = "Strength of high-frequency rumble motors (0% disables high-frequency rumble).";
            highR.symbol = "gamecontroller";
            highR.onSetInt = [activeRumble](int32_t v) {
                activeRumble->SetHighFrequencyIntensity(static_cast<uint8_t>(std::clamp(v, 0, 100)));
                activeRumble->SaveToConfig();
                saveCVars();
            };
            out.push_back(std::move(highR));

#ifdef __TVOS__
            RowItem testR;
            testR.key = "native/rumble/test";
            testR.group = "RUMBLE";
            testR.title = "Test Rumble";
            testR.kind = RowKind::Action;
            testR.subtitle = "Pulse controller vibration";
            testR.tooltip = "Sends a short rumble pulse to verify controller vibration intensity.";
            testR.symbol = "bolt.circle";
            testR.onAction = [activeRumble]() {
                activeRumble->StartRumble();
                dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.35 * NSEC_PER_SEC)),
                               dispatch_get_main_queue(), ^{
                                   activeRumble->StopRumble();
                               });
            };
            out.push_back(std::move(testR));
#endif
        } else {
            RowItem addR;
            addR.key = "native/rumble/enable";
            addR.group = "RUMBLE";
            addR.title = "Enable Gamepad Rumble";
            addR.kind = RowKind::Action;
            addR.subtitle = "Currently disabled";
            addR.tooltip = "Restores the default gamepad rumble mapping for this controller port.";
            addR.symbol = "gamecontroller";
            addR.onAction = [rumble]() {
                rumble->AddDefaultMappings(Ship::PhysicalDeviceType::SDLGamepad);
                saveCVars();
            };
            out.push_back(std::move(addR));
        }
    }

#ifdef __TVOS__
    // Gyroscope
    if (auto gyro = ctrl->GetGyro()) {
        auto gMap = gyro->GetGyroMapping();
        if (gMap) {
            RowItem gSens;
            gSens.key = "native/gyro/sens";
            gSens.group = "GYROSCOPE";
            gSens.title = "Gyro Sensitivity";
            gSens.kind = RowKind::IntSlider;
            gSens.intValue = gMap->GetSensitivityPercent();
            gSens.intMin = 0;
            gSens.intMax = 250;
            gSens.intStep = 5;
            gSens.intDefault = GYRO_SENSITIVITY_DEFAULT;
            gSens.intFormatter = [](int32_t v) { return std::to_string(v) + "%"; };
            gSens.subtitle = gSens.intFormatter(gSens.intValue);
            gSens.tooltip = "Adjusts motion aiming sensitivity for controllers with a built-in gyroscope (such as DualSense or Switch Pro).";
            gSens.symbol = "gamecontroller";
            gSens.onSetInt = [gMap](int32_t v) {
                gMap->SetSensitivity(static_cast<uint8_t>(std::clamp(v, 0, 250)));
                gMap->SaveToConfig();
                saveCVars();
            };
            out.push_back(std::move(gSens));

            RowItem gRecal;
            gRecal.key = "native/gyro/recal";
            gRecal.group = "GYROSCOPE";
            gRecal.title = "Recalibrate Gyroscope";
            gRecal.kind = RowKind::Action;
            gRecal.subtitle = "Hold controller steady, then press A";
            gRecal.tooltip = "Sets the controller's current resting orientation as the neutral gyroscope baseline.";
            gRecal.symbol = "arrow.counterclockwise";
            gRecal.onAction = [gMap]() {
                gMap->Recalibrate();
                gMap->SaveToConfig();
                saveCVars();
            };
            out.push_back(std::move(gRecal));

            RowItem gClear;
            gClear.key = "native/gyro/clear";
            gClear.group = "GYROSCOPE";
            gClear.title = "Disable Gyroscope Mapping";
            gClear.kind = RowKind::Action;
            gClear.subtitle = "Clears active gyro mapping";
            gClear.tooltip = "Disables motion aiming for this controller port.";
            gClear.symbol = "trash";
            gClear.onAction = [gyro]() {
                gyro->ClearGyroMapping();
                gyro->SaveGyroMappingIdToConfig();
                saveCVars();
            };
            out.push_back(std::move(gClear));
        } else {
            RowItem gBind;
            gBind.key = "native/gyro/bind";
            gBind.group = "GYROSCOPE";
            gBind.title = "Assign Controller Gyroscope";
            gBind.kind = RowKind::Action;
            gBind.subtitle = "Not configured";
            gBind.tooltip = "Press A and then press any button on a gyroscope-capable controller (DualSense, DualShock 4, Switch Pro) to enable motion aiming.";
            gBind.symbol = "gamecontroller";
            gBind.onAction = [gyro]() {
                if (g_begin_capture) {
                    g_begin_capture("Gyroscope Controller", [gyro]() {
                        return gyro->SetGyroMappingFromRawPress();
                    });
                }
            };
            out.push_back(std::move(gBind));
        }
    }
#else
    MobileGyro::Ensure(port);
    RowItem enabled;
    enabled.group = "GYROSCOPE";
    enabled.key = "gyro/enabled";
    enabled.title = "Enable Gyro";
    enabled.kind = RowKind::BoolToggle;
    enabled.boolValue = MobileGyro::Enabled(port);
    enabled.onToggle = [port](bool on) { MobileGyro::Enable(port, on); };
    out.push_back(enabled);
    if (!enabled.boolValue) return out;

    RowItem src;
    src.group = enabled.group;
    src.key = "gyro/source";
    src.title = "Gyro Source";
    src.kind = RowKind::ComboChoice;
    src.subtitle = MobileGyro::SelectedName(port);
    const auto sources = MobileGyro::Sources();
    const bool builtin = MobileGyro::BuiltinAvailable();
    const bool external = MobileGyro::UsesController(port);
    src.choiceLabels.emplace_back("Default controller");
    if (builtin) src.choiceLabels.emplace_back("Built-in gyro");
    for (auto& source : sources) src.choiceLabels.push_back(source.name);
    src.selectedChoiceIndex = -1;
    for (int i = 1; i < (int)src.choiceLabels.size(); ++i)
        if (src.choiceLabels[i] == src.subtitle) src.selectedChoiceIndex = i;
    src.onChoose = [port, sources, builtin](int i) {
        if (!i) MobileGyro::SelectDefault(port);
        else if (builtin && i == 1) MobileGyro::Select(port, nullptr);
        else {
            auto& source = sources.at(i - 1 - builtin);
            for (auto& live : MobileGyro::Sources())
                if (source.instance == live.instance && source.key == live.key) {
                    MobileGyro::Select(port, &live);
                    break;
                }
        }
    };
    out.push_back(std::move(src));
    auto mapping = ctrl->GetGyro() ? ctrl->GetGyro()->GetGyroMapping() : nullptr;
    const auto prefix = CVAR_PREFIX_CONTROLLERS ".GyroMappings.P" + std::to_string(port) +
                        (external ? ".Controller" : ".Device");
    for (bool horizontal : {true, false}) {
        RowItem gain;
        gain.group = enabled.group;
        gain.title = horizontal ? "Horizontal Sensitivity" : "Vertical Sensitivity";
        gain.kind = RowKind::IntSlider;
        gain.key = prefix + (horizontal ? "HorizontalSensitivity" : "VerticalSensitivity");
        gain.intMax = 300;
        gain.intDefault = external && horizontal ? 150 : 100;
        int initial = gain.intDefault;
#ifdef __ANDROID__
        if (!external && mapping) initial = mapping->GetSensitivityPercent();
#endif
        gain.intValue = CVarGetInteger(gain.key.c_str(), initial);
        gain.intFormatter = [](int v) { return std::to_string(v) + "%"; };
        gain.subtitle = gain.intFormatter(gain.intValue);
        gain.onSetInt = [key = gain.key](int v) { CVarSetInteger(key.c_str(), v); saveCVars(); };
        out.push_back(std::move(gain));
    }
    if (mapping) {
        RowItem calibrate;
        calibrate.group = enabled.group;
        calibrate.key = "gyro/calibrate";
        calibrate.kind = RowKind::Action;
        calibrate.title = "Recalibrate Gyro";
        calibrate.tooltip = "Keep the selected device still during calibration.";
        calibrate.onAction = [mapping]() { mapping->Recalibrate(); saveCVars(); };
        out.push_back(std::move(calibrate));
    }
#endif

    return out;
}


} // namespace SohTV
