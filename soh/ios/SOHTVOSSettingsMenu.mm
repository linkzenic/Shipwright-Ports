// Native UIKit Apple TV Settings Menu for Ship of Harkinian,
// modeled on the BlueWake / Wind Waker HD / Dusklight tvOS two-pane menu style.
#ifdef __TVOS__

#import <Foundation/Foundation.h>
#import <GameController/GameController.h>
#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>

#include "SOHTVOSSettingsMenu.h"
#include "SOHTVOSFileServer.h"
#include "SOHiCloudSync.h"
#include "SOHNearbySync.h"

#include "soh/Enhancements/Presets/Presets.h"
#include "soh/Enhancements/controls/ControllerHud.h"
#include "soh/Enhancements/controls/InputViewer.h"
#include "soh/Enhancements/mod_menu.h"
#include "soh/GameVersions.h"
#include "soh/OTRGlobals.h"
#include "soh/ResourceManagerHelpers.h"
#include "soh/SohGui/Menu.h"
#include "soh/SohGui/SohGui.hpp"
#include "soh/SohGui/SohMenu.h"
#include "soh/cvar_prefixes.h"

#include <SDL2/SDL.h>
#include <libultraship/bridge/consolevariablebridge.h>
#include <ship/Context.h>
#include <ship/audio/Audio.h>
#include <ship/controller/controldeck/ControlDeck.h>
#include <ship/controller/controldevice/controller/Controller.h>
#include <ship/window/Window.h>
#include <ship/window/gui/ConsoleWindow.h>
#include <ship/window/gui/Gui.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

extern "C" {
#include "include/z64audio.h"
#include "variables.h"
}

namespace {

enum class SOHSettingsInput {
    Toggle,
    Up,
    Down,
    Left,
    Right,
    PreviousTab,
    NextTab,
    PreviousSubTab,
    NextSubTab,
    Confirm,
    Back
};

// Shared SOH settings and dialog palette
static UIColor* tvPaper() {
    return [UIColor colorWithRed:0.86 green:0.92 blue:1.0 alpha:1.0];
}
static UIColor* tvTrim() {
    return UIColor.whiteColor;
}
static UIColor* tvActiveBlue() {
    return [UIColor colorWithRed:0.12 green:0.39 blue:0.80 alpha:1.0];
}
static UIColor* tvWarnAmber() {
    return [UIColor colorWithRed:0.98 green:0.68 blue:0.36 alpha:1.0];
}

// Clean ImGui "##..." suffixes and trailing printf formats like ": %d %%" from SOH widget names.
static std::string cleanWidgetLabel(const std::string& raw) {
    std::string s = raw;
    if (auto pos = s.find("##"); pos != std::string::npos) {
        s.erase(pos);
    }
    // Strip trailing printf placeholders such as ": %d %%", ": %.1f", ": %d"
    if (auto pct = s.find('%'); pct != std::string::npos) {
        size_t cut = pct;
        while (cut > 0 && (s[cut - 1] == ' ' || s[cut - 1] == ':')) {
            --cut;
        }
        s.erase(cut);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == ':')) {
        s.pop_back();
    }
    // Strip FontAwesome private-use glyphs if any appear at the start
    while (s.size() >= 3 && static_cast<unsigned char>(s[0]) == 0xEF) {
        s.erase(0, 3);
        while (!s.empty() && s.front() == ' ') {
            s.erase(0, 1);
        }
    }
    return s;
}

static std::string formatSliderFloat(float value, const UIWidgets::FloatSliderOptions& opts) {
    char buf[96] = {};
    const float displayVal = opts.isPercentage ? (value * 100.0f) : value;
    const char* fmt = (opts.format && opts.format[0]) ? opts.format : (opts.isPercentage ? "%.0f%%" : "%.2f");
    std::snprintf(buf, sizeof(buf), fmt, displayVal);
    return std::string(buf);
}

static std::string formatSliderInt(int32_t value, const UIWidgets::IntSliderOptions& opts, const std::string& rawName) {
    char buf[96] = {};
    if (opts.format && opts.format[0]) {
        std::snprintf(buf, sizeof(buf), opts.format, value);
    } else if (rawName.find("%%") != std::string::npos) {
        std::snprintf(buf, sizeof(buf), "%d%%", value);
    } else {
        std::snprintf(buf, sizeof(buf), "%d", value);
    }
    return std::string(buf);
}

static std::string formatBtnMask(int32_t mask) {
    if (mask == 0) return "None";
    struct BitLabel {
        uint32_t bit;
        const char* label;
    };
    static const BitLabel kBits[] = {
        { BTN_A, "A" },       { BTN_B, "B" },       { BTN_Z, "Z" },       { BTN_START, "Start" },
        { BTN_DUP, "D-Up" },  { BTN_DDOWN, "D-Down" }, { BTN_DLEFT, "D-Left" }, { BTN_DRIGHT, "D-Right" },
        { BTN_L, "L" },       { BTN_R, "R" },       { BTN_CUP, "C-Up" },  { BTN_CDOWN, "C-Down" },
        { BTN_CLEFT, "C-Left" }, { BTN_CRIGHT, "C-Right" },
        { BTN_CUSTOM_MODIFIER1, "Mod 1" }, { BTN_CUSTOM_MODIFIER2, "Mod 2" },
    };
    std::string out;
    for (const auto& b : kBits) {
        if ((static_cast<uint32_t>(mask) & b.bit) != 0) {
            if (!out.empty()) out += " + ";
            out += b.label;
        }
    }
    return out.empty() ? std::to_string(mask) : out;
}

static bool isOverlayToggleWindow(const std::string& windowName) {
    // Only non-interactive HUD overlays are ever toggled from tvOS Settings;
    // interactive ImGui popup windows are never opened on Apple TV.
    static const std::set<std::string> kOverlays = {
        "Input Viewer",
        "Item Tracker",
        "Entrance Tracker",
        "Check Tracker",
        "Hint Tracker",
        "Additional Timers",
    };
    return kOverlays.count(windowName) > 0;
}

static void saveCVars() {
    auto ctx = Ship::Context::GetRawInstance();
    if (ctx && ctx->GetWindow() && ctx->GetWindow()->GetGui()) {
        ctx->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
    }
}

// Unified row model for the left pane
enum class RowKind {
    BoolToggle,
    ComboChoice,
    IntSlider,
    FloatSlider,
    Action,
    ActionList,
    Info,
    WindowToggle,
};

struct ActionOption {
    std::string label;
    bool destructive = false;
    bool keepDetailOpen = false;
    bool requiresConfirm = false;
    std::string confirmTitle;
    std::string confirmBody;
    std::string confirmButton;
    std::function<void()> onSelect;
};

struct RowItem {
    std::string key;
    std::string group;
    std::string title;
    std::string subtitle;
    std::string tooltip;
    std::string symbol;
    RowKind kind = RowKind::Info;
    bool disabled = false;
    std::string disabledReason;
    bool boolValue = false;

    // Combo choices
    std::vector<int32_t> choiceKeys;
    std::vector<std::string> choiceLabels;
    int selectedChoiceIndex = 0;

    // Right-pane multi-action list (e.g. Controller Binding edit / Mod load order)
    std::vector<ActionOption> actionOptions;

    // Int slider
    int32_t intValue = 0;
    int32_t intMin = 0;
    int32_t intMax = 100;
    int32_t intStep = 1;
    int32_t intDefault = 0;
    std::function<std::string(int32_t)> intFormatter;

    // Float slider
    float floatValue = 0.0f;
    float floatMin = 0.0f;
    float floatMax = 1.0f;
    float floatStep = 0.05f;
    float floatDefault = 1.0f;
    bool floatIsPercent = false;
    std::function<std::string(float)> floatFormatter;

    // Confirm prompt for destructive/major actions
    bool requiresConfirm = false;
    std::string confirmTitle;
    std::string confirmBody;
    std::string confirmButton;

    // Callbacks
    std::function<void(bool)> onToggle;
    std::function<void(int)> onChoose;
    std::function<void(int32_t)> onSetInt;
    std::function<void(float)> onSetFloat;
    std::function<void()> onAction;
};

struct SubTabDef {
    std::string title;
    std::string symbol;
    std::function<std::vector<RowItem>(Ship::Menu*)> builder;
    bool liveRefresh = false;
};

struct TopTabDef {
    std::string shortLabel;
    std::string fullTitle;
    std::string symbol;
    std::vector<SubTabDef> subTabs;
};

static std::string symbolForRow(const std::string& group, const std::string& title, RowKind kind) {
    auto has = [](const std::string& hay, const char* needle) {
        std::string lo = hay;
        std::transform(lo.begin(), lo.end(), lo.begin(), ::tolower);
        return lo.find(needle) != std::string::npos;
    };
    if (has(title, "fps") || has(title, "refresh") || has(title, "vsync")) return "gauge.medium";
    if (has(title, "resolution") || has(title, "msaa") || has(title, "anti-aliasing") || has(title, "texture") || has(title, "renderer")) return "tv";
    if (has(title, "volume") || has(title, "music") || has(title, "sfx") || has(title, "fanfare") || has(title, "audio") || has(title, "mute")) return "speaker.wave.2";
    if (has(title, "icloud")) return "icloud";
    if (has(title, "transfer") || has(title, "server") || has(title, "network") || has(title, "anchor") || has(title, "crowd") || has(title, "sail")) return "network";
    if (has(title, "save") || has(title, "incoming")) return "externaldrive";
    if (has(title, "controller") || has(title, "binding") || has(title, "input") || has(title, "gyro") || has(title, "rumble") || has(title, "d-pad") || has(title, "stick")) return "gamecontroller";
    if (has(title, "camera") || has(title, "free look")) return "video";
    if (has(title, "hud") || has(title, "notification") || has(title, "timer")) return "rectangle.inset.filled";
    if (has(title, "infinite") || has(group, "infinite")) return "infinity";
    if (has(title, "cheat") || has(title, "moon jump") || has(title, "no clip") || has(title, "beta quest")) return "sparkles";
    if (has(title, "mod") || has(title, "alternate assets")) return "puzzlepiece.extension";
    if (has(title, "cosmetic") || has(title, "color") || has(title, "theme")) return "paintpalette";
    if (has(title, "preset")) return "slider.horizontal.3";
    if (has(title, "random") || has(title, "seed") || has(title, "tracker") || has(title, "plando") || has(title, "spoiler")) return "shuffle";
    if (has(title, "reset") || has(title, "clear")) return "arrow.counterclockwise";
    if (has(title, "language") || has(title, "translate")) return "globe";
    if (has(title, "warp") || has(title, "boot")) return "location";
    if (has(title, "debug") || has(title, "console") || has(title, "viewer") || has(title, "log")) return "wrench.and.screwdriver";
    if (has(title, "classic")) return "macwindow";
    if (has(title, "heart") || has(title, "damage") || has(title, "health")) return "heart";
    if (has(title, "time") || has(title, "day") || has(title, "night") || has(title, "speed") || has(title, "skip")) return "clock";
    if (kind == RowKind::Action) return "bolt.circle";
    return "slider.horizontal.3";
}

// Global bridge state
static Ship::Menu* g_soh_menu = nullptr;
static std::atomic<bool> g_open{ false };
static std::atomic<bool> g_capturing_input{ false };
static std::atomic<bool> g_close_requested{ false };
static std::atomic<bool> g_classic_requested{ false };
static uint8_t g_selected_port = 0;
static std::function<void(const std::string& label, std::function<bool()> pollFn)> g_begin_capture;

// Extract live RowItems directly from a SOH Menu SidebarEntry (preserving all tooltips, callbacks, preFuncs, and disabled reasons!).
static void appendSidebarWidgets(std::vector<RowItem>& out,
                                 Ship::Menu* menu,
                                 const std::string& headerName,
                                 const std::string& sidebarName,
                                 const std::string& defaultGroup = "",
                                 const std::set<std::string>& onlyGroups = {},
                                 const std::set<std::string>& skipNames = {}) {
    if (!menu) return;
    auto& entries = menu->GetMenuEntries();
    auto hIt = entries.find(headerName);
    if (hIt == entries.end()) return;
    auto sIt = hIt->second.sidebars.find(sidebarName);
    if (sIt == hIt->second.sidebars.end()) return;

    // Run registered menu update functions for this section/sidebar if any
    if (MenuInit::GetUpdateFuncs().contains(headerName) &&
        MenuInit::GetUpdateFuncs()[headerName].contains(sidebarName)) {
        for (auto& fn : MenuInit::GetUpdateFuncs()[headerName][sidebarName]) {
            fn();
        }
    }

    auto& disabledMap = menu->GetDisabledMap();
    const bool raceLock = CVarGetInteger(CVAR_SETTING("DisableChanges"), 0) != 0;

    for (size_t col = 0; col < sIt->second.columnWidgets.size(); ++col) {
        std::string currentGroup = defaultGroup;
        auto& colWidgets = sIt->second.columnWidgets[col];
        for (size_t idx = 0; idx < colWidgets.size(); ++idx) {
            WidgetInfo& w = colWidgets[idx];

            // Evaluate preFunc for dynamic visibility/disabling/dynamic comboMap updates
            w.ResetDisables();
            if (w.preFunc != nullptr) {
                w.preFunc(w);
            }
            if (w.isHidden) continue;

            if (w.type == WIDGET_SEPARATOR_TEXT) {
                currentGroup = cleanWidgetLabel(w.name);
                continue;
            }
            if (w.type == WIDGET_SEPARATOR || w.type == WIDGET_SEARCH || w.type == WIDGET_CUSTOM ||
                w.type == WIDGET_INPUT || w.type == WIDGET_CVAR_INPUT || w.type == WIDGET_CVAR_COLOR_PICKER ||
                w.type == WIDGET_COLOR_PICKER) {
                continue;
            }

            if (!onlyGroups.empty() && onlyGroups.count(currentGroup) == 0) {
                continue;
            }

            std::string label = cleanWidgetLabel(w.name);
            if (label.empty() || skipNames.count(label) > 0 || skipNames.count(w.name) > 0) {
                continue;
            }

            // Build disabled state & reason
            bool isDisabled = w.options ? w.options->disabled : false;
            std::string disabledReason = (w.options && !w.options->disabledTooltip.empty()) ? w.options->disabledTooltip : "";
            if (!w.activeDisables.empty()) {
                isDisabled = true;
                std::string reasons = "Unavailable because:";
                for (auto opt : w.activeDisables) {
                    if (disabledMap.contains(opt)) {
                        reasons += "\n• ";
                        reasons += disabledMap.at(opt).reason;
                    }
                }
                disabledReason = reasons;
            }
            if (w.raceDisable && raceLock) {
                isDisabled = true;
                disabledReason = "Disabled while Race Lockout is active.";
            }

            RowItem item;
            item.key = headerName + "/" + sidebarName + "/" + std::to_string(col) + "/" + std::to_string(idx) + "/" + w.name;
            item.group = currentGroup;
            std::transform(item.group.begin(), item.group.end(), item.group.begin(), ::toupper);
            item.title = label;
            item.tooltip = (w.options && !w.options->tooltip.empty()) ? w.options->tooltip : "";
            item.disabled = isDisabled;
            item.disabledReason = disabledReason;

            WidgetInfo* wPtr = &w;

            switch (w.type) {
                case WIDGET_CVAR_CHECKBOX: {
                    if (!w.cVar) continue;
                    auto opts = std::static_pointer_cast<UIWidgets::CheckboxOptions>(w.options);
                    bool cur = CVarGetInteger(w.cVar, opts->defaultValue ? 1 : 0) != 0;
                    item.kind = RowKind::BoolToggle;
                    item.boolValue = cur;
                    item.subtitle = cur ? "On" : "Off";
                    item.onToggle = [wPtr](bool val) {
                        CVarSetInteger(wPtr->cVar, val ? 1 : 0);
                        saveCVars();
                        if (wPtr->callback) wPtr->callback(*wPtr);
                    };
                } break;

                case WIDGET_CHECKBOX: {
                    bool* ptr = std::holds_alternative<bool*>(w.valuePointer) ? std::get<bool*>(w.valuePointer) : nullptr;
                    if (!ptr) continue;
                    item.kind = RowKind::BoolToggle;
                    item.boolValue = *ptr;
                    item.subtitle = *ptr ? "On" : "Off";
                    item.onToggle = [wPtr, ptr](bool val) {
                        *ptr = val;
                        if (wPtr->callback) wPtr->callback(*wPtr);
                    };
                } break;

                case WIDGET_CVAR_COMBOBOX: {
                    if (!w.cVar) continue;
                    auto opts = std::static_pointer_cast<UIWidgets::ComboboxOptions>(w.options);
                    if (opts->comboMap.empty()) continue;
                    int32_t cur = CVarGetInteger(w.cVar, static_cast<int32_t>(opts->defaultIndex));
                    item.kind = RowKind::ComboChoice;
                    int selIdx = 0;
                    int i = 0;
                    for (const auto& [k, v] : opts->comboMap) {
                        item.choiceKeys.push_back(k);
                        item.choiceLabels.push_back(v ? v : "");
                        if (k == cur) selIdx = i;
                        ++i;
                    }
                    item.selectedChoiceIndex = selIdx;
                    item.subtitle = item.choiceLabels[selIdx];
                    item.onChoose = [wPtr, keys = item.choiceKeys](int chosenIdx) {
                        if (chosenIdx < 0 || chosenIdx >= static_cast<int>(keys.size())) return;
                        CVarSetInteger(wPtr->cVar, keys[chosenIdx]);
                        saveCVars();
                        if (wPtr->callback) wPtr->callback(*wPtr);
                    };
                } break;

                case WIDGET_COMBOBOX: {
                    int32_t* ptr = std::holds_alternative<int32_t*>(w.valuePointer) ? std::get<int32_t*>(w.valuePointer) : nullptr;
                    auto opts = std::static_pointer_cast<UIWidgets::ComboboxOptions>(w.options);
                    if (!ptr || opts->comboMap.empty()) continue;
                    int32_t cur = *ptr;
                    item.kind = RowKind::ComboChoice;
                    int selIdx = 0;
                    int i = 0;
                    for (const auto& [k, v] : opts->comboMap) {
                        item.choiceKeys.push_back(k);
                        item.choiceLabels.push_back(v ? v : "");
                        if (k == cur) selIdx = i;
                        ++i;
                    }
                    item.selectedChoiceIndex = selIdx;
                    item.subtitle = item.choiceLabels[selIdx];
                    item.onChoose = [wPtr, ptr, keys = item.choiceKeys](int chosenIdx) {
                        if (chosenIdx < 0 || chosenIdx >= static_cast<int>(keys.size())) return;
                        *ptr = keys[chosenIdx];
                        if (wPtr->callback) wPtr->callback(*wPtr);
                    };
                } break;

                case WIDGET_AUDIO_BACKEND: {
                    const auto& bmap = menu->GetAvailableAudioBackendsMap();
                    if (bmap.size() <= 1) continue;
                    auto cur = Ship::Context::GetRawInstance()->GetAudio()->GetCurrentAudioBackend();
                    item.kind = RowKind::ComboChoice;
                    item.tooltip = "Sets the audio API used by the game. Requires a relaunch to take effect.";
                    int selIdx = 0, i = 0;
                    for (const auto& [k, v] : bmap) {
                        item.choiceKeys.push_back(static_cast<int32_t>(k));
                        item.choiceLabels.push_back(v ? v : "");
                        if (k == cur) selIdx = i;
                        ++i;
                    }
                    item.selectedChoiceIndex = selIdx;
                    item.subtitle = item.choiceLabels[selIdx];
                    item.onChoose = [keys = item.choiceKeys](int chosenIdx) {
                        if (chosenIdx < 0 || chosenIdx >= static_cast<int>(keys.size())) return;
                        Ship::Context::GetRawInstance()->GetAudio()->SetCurrentAudioBackend(
                            static_cast<Ship::AudioBackend>(keys[chosenIdx]));
                    };
                } break;

                case WIDGET_VIDEO_BACKEND: {
                    const auto& bmap = menu->GetAvailableWindowBackendsMap();
                    if (bmap.size() <= 1) continue;
                    auto cur = menu->GetConfigWindowBackend();
                    item.kind = RowKind::ComboChoice;
                    item.tooltip = "Sets the renderer API used by the game. Requires a relaunch to take effect.";
                    int selIdx = 0, i = 0;
                    for (const auto& [k, v] : bmap) {
                        item.choiceKeys.push_back(static_cast<int32_t>(k));
                        item.choiceLabels.push_back(v ? v : "");
                        if (k == cur) selIdx = i;
                        ++i;
                    }
                    item.selectedChoiceIndex = selIdx;
                    item.subtitle = item.choiceLabels[selIdx];
                    item.onChoose = [menu, keys = item.choiceKeys](int chosenIdx) {
                        if (chosenIdx < 0 || chosenIdx >= static_cast<int>(keys.size())) return;
                        menu->SetConfigWindowBackend(static_cast<Fast::WindowBackend>(keys[chosenIdx]));
                    };
                } break;

                case WIDGET_CVAR_SLIDER_INT: {
                    if (!w.cVar) continue;
                    auto opts = std::static_pointer_cast<UIWidgets::IntSliderOptions>(w.options);
                    int32_t cur = CVarGetInteger(w.cVar, opts->defaultValue);
                    item.kind = RowKind::IntSlider;
                    item.intValue = cur;
                    item.intMin = opts->min;
                    item.intMax = opts->max;
                    item.intStep = std::max<int32_t>(1, opts->step);
                    item.intDefault = opts->defaultValue;
                    std::string rawName = w.name;
                    item.intFormatter = [opts, rawName](int32_t v) { return formatSliderInt(v, *opts, rawName); };
                    item.subtitle = item.intFormatter(cur);
                    item.onSetInt = [wPtr, opts](int32_t v) {
                        if (opts->clamp) v = std::clamp(v, opts->min, opts->max);
                        CVarSetInteger(wPtr->cVar, v);
                        saveCVars();
                        if (wPtr->callback) wPtr->callback(*wPtr);
                    };
                } break;

                case WIDGET_SLIDER_INT: {
                    int32_t* ptr = std::holds_alternative<int32_t*>(w.valuePointer) ? std::get<int32_t*>(w.valuePointer) : nullptr;
                    if (!ptr) continue;
                    auto opts = std::static_pointer_cast<UIWidgets::IntSliderOptions>(w.options);
                    item.kind = RowKind::IntSlider;
                    item.intValue = *ptr;
                    item.intMin = opts->min;
                    item.intMax = opts->max;
                    item.intStep = std::max<int32_t>(1, opts->step);
                    item.intDefault = opts->defaultValue;
                    std::string rawName = w.name;
                    item.intFormatter = [opts, rawName](int32_t v) { return formatSliderInt(v, *opts, rawName); };
                    item.subtitle = item.intFormatter(*ptr);
                    item.onSetInt = [wPtr, ptr, opts](int32_t v) {
                        if (opts->clamp) v = std::clamp(v, opts->min, opts->max);
                        *ptr = v;
                        if (wPtr->callback) wPtr->callback(*wPtr);
                    };
                } break;

                case WIDGET_CVAR_SLIDER_FLOAT: {
                    if (!w.cVar) continue;
                    auto opts = std::static_pointer_cast<UIWidgets::FloatSliderOptions>(w.options);
                    float cur = CVarGetFloat(w.cVar, opts->defaultValue);
                    item.kind = RowKind::FloatSlider;
                    item.floatValue = cur;
                    item.floatMin = opts->min;
                    item.floatMax = opts->max;
                    item.floatStep = (opts->step > 0.0f) ? opts->step : (opts->isPercentage ? 0.05f : 0.1f);
                    item.floatDefault = opts->defaultValue;
                    item.floatIsPercent = opts->isPercentage;
                    item.floatFormatter = [opts](float v) { return formatSliderFloat(v, *opts); };
                    item.subtitle = item.floatFormatter(cur);
                    item.onSetFloat = [wPtr, opts](float v) {
                        if (opts->clamp) v = std::clamp(v, opts->min, opts->max);
                        CVarSetFloat(wPtr->cVar, v);
                        saveCVars();
                        if (wPtr->callback) wPtr->callback(*wPtr);
                    };
                } break;

                case WIDGET_SLIDER_FLOAT: {
                    float* ptr = std::holds_alternative<float*>(w.valuePointer) ? std::get<float*>(w.valuePointer) : nullptr;
                    if (!ptr) continue;
                    auto opts = std::static_pointer_cast<UIWidgets::FloatSliderOptions>(w.options);
                    item.kind = RowKind::FloatSlider;
                    item.floatValue = *ptr;
                    item.floatMin = opts->min;
                    item.floatMax = opts->max;
                    item.floatStep = (opts->step > 0.0f) ? opts->step : (opts->isPercentage ? 0.05f : 0.1f);
                    item.floatDefault = opts->defaultValue;
                    item.floatIsPercent = opts->isPercentage;
                    item.floatFormatter = [opts](float v) { return formatSliderFloat(v, *opts); };
                    item.subtitle = item.floatFormatter(*ptr);
                    item.onSetFloat = [wPtr, ptr, opts](float v) {
                        if (opts->clamp) v = std::clamp(v, opts->min, opts->max);
                        *ptr = v;
                        if (wPtr->callback) wPtr->callback(*wPtr);
                    };
                } break;

                case WIDGET_CVAR_BTN_SELECTOR: {
                    if (!w.cVar) continue;
                    auto opts = std::static_pointer_cast<UIWidgets::BtnSelectorOptions>(w.options);
                    int32_t cur = CVarGetInteger(w.cVar, opts->defaultValue);
                    struct ComboPreset {
                        int32_t mask;
                        const char* label;
                    };
                    static const ComboPreset kPresets[] = {
                        { 0, "None (Disabled)" },
                        { static_cast<int32_t>(BTN_CUSTOM_MODIFIER2), "Modifier 2" },
                        { static_cast<int32_t>(BTN_CUSTOM_MODIFIER1), "Modifier 1" },
                        { static_cast<int32_t>(BTN_L | BTN_R | BTN_START), "L + R + Start" },
                        { static_cast<int32_t>(BTN_L | BTN_Z | BTN_START), "L + Z + Start" },
                        { static_cast<int32_t>(BTN_L | BTN_R), "L + R" },
                        { static_cast<int32_t>(BTN_L), "L" },
                        { static_cast<int32_t>(BTN_R), "R" },
                        { static_cast<int32_t>(BTN_Z), "Z" },
                        { static_cast<int32_t>(BTN_DUP), "D-Up" },
                        { static_cast<int32_t>(BTN_DDOWN), "D-Down" },
                        { static_cast<int32_t>(BTN_DLEFT), "D-Left" },
                        { static_cast<int32_t>(BTN_DRIGHT), "D-Right" },
                    };
                    item.kind = RowKind::ComboChoice;
                    int selIdx = -1;
                    for (size_t pi = 0; pi < std::size(kPresets); ++pi) {
                        item.choiceKeys.push_back(kPresets[pi].mask);
                        item.choiceLabels.push_back(kPresets[pi].label);
                        if (kPresets[pi].mask == cur) selIdx = static_cast<int>(pi);
                    }
                    if (selIdx < 0) {
                        selIdx = static_cast<int>(item.choiceKeys.size());
                        item.choiceKeys.push_back(cur);
                        item.choiceLabels.push_back("Custom (" + formatBtnMask(cur) + ")");
                    }
                    item.selectedChoiceIndex = selIdx;
                    item.subtitle = item.choiceLabels[selIdx];
                    if (item.tooltip.empty()) {
                        item.tooltip = "Choose the controller button combination that activates this shortcut.";
                    }
                    item.onChoose = [wPtr, keys = item.choiceKeys](int chosenIdx) {
                        if (chosenIdx < 0 || chosenIdx >= static_cast<int>(keys.size())) return;
                        CVarSetInteger(wPtr->cVar, keys[chosenIdx]);
                        saveCVars();
                        if (wPtr->callback) wPtr->callback(*wPtr);
                    };
                } break;

                case WIDGET_BUTTON: {
                    item.kind = RowKind::Action;
                    item.subtitle = "Press A to run";
                    item.onAction = [wPtr]() {
                        if (wPtr->callback) wPtr->callback(*wPtr);
                    };
                } break;

                case WIDGET_WINDOW_BUTTON: {
                    if (!w.windowName || !w.windowName[0]) continue;
                    std::string winName = w.windowName;
                    // Never open floating ImGui popup windows on Apple TV — only toggle safe HUD overlays.
                    if (!isOverlayToggleWindow(winName)) continue;
                    auto gui = Ship::Context::GetRawInstance()->GetWindow()->GetGui();
                    auto win = gui ? gui->GetGuiWindow(winName) : nullptr;
                    if (!win) continue;

                    item.kind = RowKind::WindowToggle;
                    item.boolValue = win->IsVisible();
                    item.subtitle = item.boolValue ? "Shown" : "Hidden";
                    if (item.title.rfind("Toggle ", 0) == 0) {
                        item.title = item.title.substr(7);
                    } else if (item.title.rfind("Popout ", 0) == 0) {
                        item.title = item.title.substr(7);
                    }
                    item.onToggle = [winName](bool val) {
                        auto g = Ship::Context::GetRawInstance()->GetWindow()->GetGui();
                        if (auto target = g ? g->GetGuiWindow(winName) : nullptr) {
                            if (val) target->Show();
                            else target->Hide();
                        }
                    };
                } break;

                case WIDGET_TEXT: {
                    // Only show concise status/about text lines, skip giant desktop instructions
                    if (label.size() > 96) continue;
                    item.kind = RowKind::Info;
                    item.subtitle = "";
                } break;

                default:
                    continue;
            }

            item.symbol = symbolForRow(item.group, item.title, item.kind);
            out.push_back(std::move(item));
        }
    }
}

// Native Controller HUD rows (mirrors DrawControllerHudOptions in ControllerHud.cpp)
static void appendControllerHudRows(std::vector<RowItem>& out) {
    static constexpr const char* kStyle = CVAR_SETTING("ControllerHud.Style");
    static constexpr const char* kLabels = CVAR_SETTING("ControllerHud.Labels");
    static constexpr const char* kWindLabels = CVAR_SETTING("ControllerHud.WindLabels");
    static constexpr const char* kPreset = CVAR_SETTING("ControllerHud.PresetBindings");

    const int style = std::clamp(CVarGetInteger(kStyle, 0), 0, 2);

    RowItem styleRow;
    styleRow.key = "native/hud/style";
    styleRow.group = "CONTROLLER HUD";
    styleRow.title = "Controller HUD Style";
    styleRow.kind = RowKind::ComboChoice;
    styleRow.choiceKeys = { 0, 1, 2 };
    styleRow.choiceLabels = { "Original (N64)", "Project Restoration", "Wind Waker HD" };
    styleRow.selectedChoiceIndex = style;
    styleRow.subtitle = styleRow.choiceLabels[style];
    styleRow.tooltip = "Replaces the N64 C-button cluster with modern controller button prompts styled after Project Restoration or Wind Waker HD.";
    styleRow.symbol = "rectangle.inset.filled";
    styleRow.onChoose = [](int idx) {
        CVarSetInteger(kStyle, std::clamp(idx, 0, 2));
        saveCVars();
    };
    out.push_back(std::move(styleRow));

    if (style != 0) {
        const char* labelsKey = (style == 2) ? kWindLabels : kLabels;
        const int labelsMode = std::clamp(CVarGetInteger(labelsKey, 0), 0, 3);

        RowItem labelsRow;
        labelsRow.key = "native/hud/labels";
        labelsRow.group = "CONTROLLER HUD";
        labelsRow.title = "HUD Button Labels";
        labelsRow.kind = RowKind::ComboChoice;
        labelsRow.choiceKeys = { 0, 1, 2, 3 };
        labelsRow.choiceLabels = { "ABXY (Nintendo)", "BAYX (Xbox)", "Custom", "No Letters" };
        labelsRow.selectedChoiceIndex = labelsMode;
        labelsRow.subtitle = labelsRow.choiceLabels[labelsMode];
        labelsRow.tooltip = "Chooses which face-button letters appear inside the Controller HUD icons.";
        labelsRow.symbol = "gamecontroller";
        labelsRow.onChoose = [labelsKey](int idx) {
            CVarSetInteger(labelsKey, std::clamp(idx, 0, 3));
            saveCVars();
        };
        out.push_back(std::move(labelsRow));

        const bool preset = CVarGetInteger(kPreset, 0) != 0;
        RowItem presetRow;
        presetRow.key = "native/hud/preset";
        presetRow.group = "CONTROLLER HUD";
        presetRow.title = "Match Controller Buttons to HUD";
        presetRow.kind = RowKind::BoolToggle;
        presetRow.boolValue = preset;
        presetRow.subtitle = preset ? "On" : "Off";
        presetRow.tooltip = "Automatically maps X/Y/R to items, ZL to Z-Target, ZR to Shield, and Right-Stick Click to C-Up / Navi so your physical buttons match the HUD icons.";
        presetRow.symbol = "gamecontroller";
        presetRow.onToggle = [](bool on) {
            CVarSetInteger(kPreset, on ? 1 : 0);
            saveCVars();
        };
        out.push_back(std::move(presetRow));
    }
}

// Native Installed Mods rows (reads/writes ModMenu directly!)
static std::vector<RowItem> buildInstalledModsRows() {
    ModMenu_Refresh();
    std::vector<RowItem> out;

    const bool altAssets = CVarGetInteger(CVAR_SETTING("AltAssets"), 0) != 0;
    RowItem altRow;
    altRow.key = "native/mods/altassets";
    altRow.group = "MOD OPTIONS";
    altRow.title = "Enable Alternate Assets";
    altRow.kind = RowKind::BoolToggle;
    altRow.boolValue = altAssets;
    altRow.subtitle = altAssets ? "On" : "Off";
    altRow.tooltip = "Toggles HD texture packs and replacement models provided by enabled .o2r / .otr mods without restarting.";
    altRow.symbol = "puzzlepiece.extension";
    altRow.onToggle = [](bool on) {
        CVarSetInteger(CVAR_SETTING("AltAssets"), on ? 1 : 0);
        saveCVars();
    };
    out.push_back(std::move(altRow));

    const auto& enabled = ModMenu_GetEnabled();
    const auto& disabled = ModMenu_GetDisabled();

    for (size_t idx = 0; idx < enabled.size(); ++idx) {
        const auto& file = enabled[idx];
        RowItem r;
        r.key = "native/mod/en/" + file;
        r.group = "ENABLED MODS";
        r.title = file;
        r.kind = RowKind::ActionList;
        r.subtitle = "Enabled  •  Load Order #" + std::to_string(idx + 1);
        r.tooltip = "Enabled mod archive (priority #" + std::to_string(idx + 1) +
                    " of " + std::to_string(enabled.size()) +
                    "). Press A or Right to disable or reorder load priority. Relaunch Ship of Harkinian after changing archives.";
        r.symbol = "puzzlepiece.extension";

        if (idx > 0) {
            r.actionOptions.push_back({
                "Move Earlier in Load Order", false, true, false, "", "", "",
                [file]() { ModMenu_MoveEnabled(file, -1); }
            });
        }
        if (idx + 1 < enabled.size()) {
            r.actionOptions.push_back({
                "Move Later in Load Order", false, true, false, "", "", "",
                [file]() { ModMenu_MoveEnabled(file, 1); }
            });
        }
        r.actionOptions.push_back({
            "Disable Mod", true, false, false, "", "", "",
            [file]() { ModMenu_SetEnabled(file, false); }
        });
        out.push_back(std::move(r));
    }

    for (const auto& file : disabled) {
        RowItem r;
        r.key = "native/mod/dis/" + file;
        r.group = "DISABLED MODS";
        r.title = file;
        r.kind = RowKind::BoolToggle;
        r.boolValue = false;
        r.subtitle = "Disabled";
        r.tooltip = "Disabled mod archive. Toggle On to add it to your active load order. Relaunch Ship of Harkinian after enabling new archives.";
        r.symbol = "puzzlepiece.extension";
        r.onToggle = [file](bool on) { ModMenu_SetEnabled(file, on); };
        out.push_back(std::move(r));
    }

    if (enabled.empty() && disabled.empty()) {
        RowItem empty;
        empty.key = "native/mods/empty";
        empty.group = "INSTALLED MODS";
        empty.title = "No Mods Installed";
        empty.kind = RowKind::Info;
        empty.subtitle = "Upload .o2r or .otr mods via Apple TV File Transfer";
        empty.tooltip = "Go to SYSTEM → Saves & Transfer and turn on Web Upload Server to upload HD texture packs and mods from any browser on your home network.";
        empty.symbol = "puzzlepiece.extension";
        out.push_back(std::move(empty));
    }

    return out;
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
            std::string name = m->GetPhysicalInputName();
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
            std::string name = m->GetPhysicalInputName();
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
            saveCVars();
        };
        out.push_back(std::move(r));
    };

    // Camera & gameplay control options (from SohInputEditorWindow, without Mouse controls)
    addBoolCvar("native/ctrl/freelook", "CAMERA & GAMEPLAY", "Free Look Camera", CVAR_SETTING("FreeLook.Enabled"), false,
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

    return out;
}

// Native Input Viewer sub-tab (replaces "Popout Input Viewer Settings" popup completely!)
static std::vector<RowItem> buildInputViewerRows() {
    std::vector<RowItem> out;
    auto gui = Ship::Context::GetRawInstance()->GetWindow()->GetGui();
    auto win = gui ? gui->GetGuiWindow("Input Viewer") : nullptr;

    if (win) {
        RowItem showRow;
        showRow.key = "native/iv/show";
        showRow.group = "INPUT VIEWER OVERLAY";
        showRow.title = "Show Input Viewer";
        showRow.kind = RowKind::WindowToggle;
        showRow.boolValue = win->IsVisible();
        showRow.subtitle = showRow.boolValue ? "Shown" : "Hidden";
        showRow.tooltip = "Displays a live on-screen N64 controller input overlay during gameplay.";
        showRow.symbol = "gamecontroller";
        showRow.onToggle = [](bool val) {
            auto g = Ship::Context::GetRawInstance()->GetWindow()->GetGui();
            if (auto target = g ? g->GetGuiWindow("Input Viewer") : nullptr) {
                if (val) target->Show();
                else target->Hide();
            }
        };
        out.push_back(std::move(showRow));
    }

    // Scale slider
    {
        RowItem scale;
        scale.key = "native/iv/scale";
        scale.group = "APPEARANCE";
        scale.title = "Overlay Scale";
        scale.kind = RowKind::FloatSlider;
        scale.floatValue = CVarGetFloat(CVAR_INPUT_VIEWER("Scale"), 1.0f);
        scale.floatMin = 0.5f;
        scale.floatMax = 3.0f;
        scale.floatStep = 0.1f;
        scale.floatDefault = 1.0f;
        scale.floatFormatter = [](float v) {
            char b[32];
            std::snprintf(b, sizeof(b), "%.1fx", v);
            return std::string(b);
        };
        scale.subtitle = scale.floatFormatter(scale.floatValue);
        scale.tooltip = "Adjusts the size of the Input Viewer overlay.";
        scale.symbol = "rectangle.inset.filled";
        scale.onSetFloat = [](float v) {
            CVarSetFloat(CVAR_INPUT_VIEWER("Scale"), std::clamp(v, 0.5f, 3.0f));
            saveCVars();
        };
        out.push_back(std::move(scale));
    }

    auto addIvBool = [&](const char* key, const char* grp, const char* title, const char* cvar, bool defVal, const char* tip) {
        bool cur = CVarGetInteger(cvar, defVal ? 1 : 0) != 0;
        RowItem r;
        r.key = key;
        r.group = grp;
        r.title = title;
        r.kind = RowKind::BoolToggle;
        r.boolValue = cur;
        r.subtitle = cur ? "On" : "Off";
        r.tooltip = tip;
        r.symbol = "gamecontroller";
        r.onToggle = [cvar](bool on) {
            CVarSetInteger(cvar, on ? 1 : 0);
            saveCVars();
        };
        out.push_back(std::move(r));
    };

    addIvBool("native/iv/bg", "APPEARANCE", "Show Background", CVAR_INPUT_VIEWER("ShowBackground"), true,
              "Displays a translucent backdrop behind the Input Viewer buttons.");
    addIvBool("native/iv/angles", "APPEARANCE", "Show Analog Angles", CVAR_INPUT_VIEWER("AnalogAngles.Enabled"), false,
              "Displays numeric stick coordinates and angle values below the Input Viewer.");
    addIvBool("native/iv/dpad", "VISIBLE BUTTONS", "Show D-Pad", CVAR_INPUT_VIEWER("Dpad"), false,
              "Include the D-Pad directions in the Input Viewer overlay.");
    addIvBool("native/iv/mod1", "VISIBLE BUTTONS", "Show Modifier 1", CVAR_INPUT_VIEWER("Mod1"), false,
              "Include Modifier 1 in the Input Viewer overlay.");
    addIvBool("native/iv/mod2", "VISIBLE BUTTONS", "Show Modifier 2", CVAR_INPUT_VIEWER("Mod2"), false,
              "Include Modifier 2 in the Input Viewer overlay.");

    // Button outline mode
    {
        int cur = std::clamp(CVarGetInteger(CVAR_INPUT_VIEWER("ButtonOutlineMode"), 1), 0, 3);
        RowItem outline;
        outline.key = "native/iv/outline";
        outline.group = "APPEARANCE";
        outline.title = "Button Outline Mode";
        outline.kind = RowKind::ComboChoice;
        outline.choiceKeys = { 0, 1, 2, 3 };
        outline.choiceLabels = { "Always Shown", "Shown When Not Pressed", "Shown When Pressed", "Always Hidden" };
        outline.selectedChoiceIndex = cur;
        outline.subtitle = outline.choiceLabels[cur];
        outline.tooltip = "Controls when outlines appear around buttons in the Input Viewer.";
        outline.symbol = "rectangle.inset.filled";
        outline.onChoose = [](int idx) {
            CVarSetInteger(CVAR_INPUT_VIEWER("UseGlobalButtonOutlineMode"), 1);
            CVarSetInteger(CVAR_INPUT_VIEWER("ButtonOutlineMode"), std::clamp(idx, 0, 3));
            saveCVars();
        };
        out.push_back(std::move(outline));
    }

    // Stick visibility modes
    auto addStickVis = [&](const char* key, const char* title, const char* cvar, int defVal) {
        int cur = std::clamp(CVarGetInteger(cvar, defVal), 0, 2);
        RowItem r;
        r.key = key;
        r.group = "APPEARANCE";
        r.title = title;
        r.kind = RowKind::ComboChoice;
        r.choiceKeys = { 0, 1, 2 };
        r.choiceLabels = { "Always Shown", "Shown While Moving", "Always Hidden" };
        r.selectedChoiceIndex = cur;
        r.subtitle = r.choiceLabels[cur];
        r.tooltip = "Controls when this analog stick indicator is shown in the Input Viewer.";
        r.symbol = "gamecontroller";
        r.onChoose = [cvar](int idx) {
            CVarSetInteger(cvar, std::clamp(idx, 0, 2));
            saveCVars();
        };
        out.push_back(std::move(r));
    };

    addStickVis("native/iv/lstick", "Left Stick Display", CVAR_INPUT_VIEWER("AnalogStick.VisibilityMode"), 0);
    addStickVis("native/iv/rstick", "Right Stick Display", CVAR_INPUT_VIEWER("RightStick.VisibilityMode"), 2);

    return out;
}

// Native Presets sub-tab
static std::vector<RowItem> buildPresetsRows() {
    std::vector<RowItem> out;
    const bool raceLock = CVarGetInteger(CVAR_SETTING("DisableChanges"), 0) != 0;
    auto names = GetAllPresetNames();
    for (const auto& name : names) {
        RowItem r;
        r.key = "native/preset/" + name;
        r.group = "PRESETS";
        r.title = name;
        r.kind = RowKind::Action;
        r.subtitle = "Press A to apply preset";
        r.tooltip = "Applies the \"" + name + "\" preset configuration across its included Ship of Harkinian setting sections.";
        r.symbol = "slider.horizontal.3";
        r.disabled = raceLock;
        r.disabledReason = "Disabled while Race Lockout is active.";
        r.requiresConfirm = true;
        r.confirmTitle = "Apply Preset \"" + name + "\"?";
        r.confirmBody = "This updates your Ship of Harkinian settings to match the \"" + name + "\" preset. You can adjust any individual option afterward.";
        r.confirmButton = "Apply Preset";
        r.onAction = [name]() { applyPreset(name); };
        out.push_back(std::move(r));
    }
    if (out.empty()) {
        RowItem empty;
        empty.key = "native/preset/none";
        empty.group = "PRESETS";
        empty.title = "No Presets Found";
        empty.kind = RowKind::Info;
        empty.subtitle = "Upload presets via Apple TV File Transfer";
        empty.tooltip = "No built-in or user presets were found in the presets directory.";
        empty.symbol = "slider.horizontal.3";
        out.push_back(std::move(empty));
    }
    return out;
}

// Native Saves & Transfer sub-tab (Apple TV File Transfer + iCloud Save Sync + Save Conflicts)
static std::vector<RowItem> buildSavesTransferRows() {
    std::vector<RowItem> out;

    // Apple TV File Transfer
    char transferStatus[512] = {};
    SOHTVOSFileServer_GetStatus(transferStatus, sizeof(transferStatus));
    const bool serverRunning = SOHTVOSFileServer_IsRunning() != 0;

    RowItem srvToggle;
    srvToggle.key = "native/tvos/fileserver";
    srvToggle.group = "APPLE TV FILE TRANSFER";
    srvToggle.title = "Web Upload Server";
    srvToggle.kind = RowKind::BoolToggle;
    srvToggle.boolValue = serverRunning;
    srvToggle.subtitle = serverRunning ? "Running on local network" : "Off";
    srvToggle.tooltip = std::string(transferStatus[0] ? transferStatus : "Starts a private local-network web page for uploading ROMs, game archives, saves, and mods from a computer or phone.");
    srvToggle.symbol = "network";
    srvToggle.onToggle = [](bool on) {
        if (on) SOHTVOSFileServer_Start();
        else SOHTVOSFileServer_Stop();
    };
    out.push_back(std::move(srvToggle));

    RowItem srvInfo;
    srvInfo.key = "native/tvos/fileserver_status";
    srvInfo.group = "APPLE TV FILE TRANSFER";
    srvInfo.title = "Transfer Address & Status";
    srvInfo.kind = RowKind::Info;
    srvInfo.subtitle = transferStatus[0] ? transferStatus : "Server is stopped.";
    srvInfo.tooltip = std::string(transferStatus[0] ? transferStatus : "Turn on Web Upload Server above to see your Apple TV's local upload URL.") +
                      "\n\nOpen this URL in Safari or any browser on the same Wi-Fi network to upload .z64 ROMs, .o2r mods, and saves.";
    srvInfo.symbol = "network";
    out.push_back(std::move(srvInfo));

    // iCloud Save Sync
    const bool icloudOn = CVarGetInteger(CVAR_SETTING("iCloudSync.Saves"), 0) != 0;
    char cloudStatus[384] = {};
    SOHiCloudSync_GetStatus(cloudStatus, sizeof(cloudStatus));

    RowItem icloudToggle;
    icloudToggle.key = "native/tvos/icloud_toggle";
    icloudToggle.group = "ICLOUD SAVE SYNC";
    icloudToggle.title = "Sync Saves with iCloud";
    icloudToggle.kind = RowKind::BoolToggle;
    icloudToggle.boolValue = icloudOn;
    icloudToggle.subtitle = icloudOn ? "On" : "Off";
    icloudToggle.tooltip = "Synchronizes your save slots and global save across iPhone, iPad, and Apple TV through your private iCloud account.";
    icloudToggle.symbol = "icloud";
    icloudToggle.onToggle = [](bool on) {
        CVarSetInteger(CVAR_SETTING("iCloudSync.Saves"), on ? 1 : 0);
        saveCVars();
        if (on) SOHiCloudSync_SyncNow();
    };
    out.push_back(std::move(icloudToggle));

    RowItem icloudSyncNow;
    icloudSyncNow.key = "native/tvos/icloud_now";
    icloudSyncNow.group = "ICLOUD SAVE SYNC";
    icloudSyncNow.title = "Sync Saves Now";
    icloudSyncNow.kind = RowKind::Action;
    icloudSyncNow.disabled = !icloudOn;
    icloudSyncNow.disabledReason = "Enable Sync Saves with iCloud first.";
    icloudSyncNow.subtitle = icloudOn ? (cloudStatus[0] ? cloudStatus : "Ready") : "iCloud sync is off";
    icloudSyncNow.tooltip = std::string("Status: ") + (icloudOn && cloudStatus[0] ? cloudStatus : "iCloud save sync is off.") +
                            "\n\nChecks for cloud changes and uploads newer local saves. A newer cloud save is loaded safely on restart.";
    icloudSyncNow.symbol = "icloud";
    icloudSyncNow.onAction = []() {
        if (CVarGetInteger(CVAR_SETTING("iCloudSync.Saves"), 0)) {
            SOHiCloudSync_SyncNow();
        }
    };
    out.push_back(std::move(icloudSyncNow));

    // Save Conflicts (Incoming Save Review)
    bool anyConflict = false;
    for (int slot = 0; slot < 4; ++slot) {
        char summary[1024] = {};
        int versions = SOHNearbySync_GetSlot(slot, summary, sizeof(summary));
        if (!versions) continue;
        anyConflict = true;

        if (versions == 1) {
            RowItem useIn;
            useIn.key = "native/tvos/conflict_use_" + std::to_string(slot);
            useIn.group = "SAVE CONFLICTS";
            useIn.title = "Slot " + std::to_string(slot + 1) + ": Use Incoming Save";
            useIn.kind = RowKind::Action;
            useIn.subtitle = "Replace local slot with incoming save";
            useIn.tooltip = std::string(summary) + "\n\nReturns to File Select without saving current gameplay.";
            useIn.symbol = "externaldrive";
            useIn.requiresConfirm = true;
            useIn.confirmTitle = "Use Incoming Save for Slot " + std::to_string(slot + 1) + "?";
            useIn.confirmBody = std::string(summary) + "\n\nThis returns to File Select without saving current unsaved gameplay.";
            useIn.confirmButton = "Use Incoming";
            useIn.onAction = [slot]() { SOHNearbySync_ChooseSlot(slot, 1); };
            out.push_back(std::move(useIn));
        }

        RowItem keepLoc;
        keepLoc.key = "native/tvos/conflict_keep_" + std::to_string(slot);
        keepLoc.group = "SAVE CONFLICTS";
        keepLoc.title = "Slot " + std::to_string(slot + 1) + ": Keep Local Save";
        keepLoc.kind = RowKind::Action;
        keepLoc.subtitle = "Keep this Apple TV's local save";
        keepLoc.tooltip = std::string(summary) + "\n\nDismisses the incoming version for this slot.";
        keepLoc.symbol = "externaldrive";
        keepLoc.onAction = [slot]() { SOHNearbySync_ChooseSlot(slot, 0); };
        out.push_back(std::move(keepLoc));
    }

    if (!anyConflict) {
        RowItem noConf;
        noConf.key = "native/tvos/conflict_none";
        noConf.group = "SAVE CONFLICTS";
        noConf.title = "Incoming Save Review";
        noConf.kind = RowKind::Info;
        noConf.subtitle = "No incoming saves need review";
        noConf.tooltip = "When a newer or conflicting save arrives from iCloud, each slot can be reviewed individually here before replacing your local save.";
        noConf.symbol = "externaldrive";
        out.push_back(std::move(noConf));
    }

    return out;
}

// Native Controls Guide row for INPUT -> Guide
static std::vector<RowItem> buildControlsGuideRows() {
    std::vector<RowItem> out;
    auto add = [&](const char* key, const char* grp, const char* title, const char* sub, const char* body, const char* sym) {
        RowItem r;
        r.key = key;
        r.group = grp;
        r.title = title;
        r.subtitle = sub;
        r.tooltip = body;
        r.kind = RowKind::Info;
        r.symbol = sym;
        out.push_back(std::move(r));
    };
    add("guide/menu", "APPLE TV SETTINGS MENU", "Open / Close Settings", "Minus (-) or Back button",
        "Press Minus (-) / Back on your game controller (or standalone Left Joy-Con Minus) at any time to open or close this Settings menu.\n\n"
        "• L / R: Switch top-level tabs\n"
        "• ZL / ZR: Switch sub-tabs (or page scroll)\n"
        "• D-Pad / Left Stick: Navigate rows\n"
        "• Left / Right: Toggle switches or adjust sliders\n"
        "• A: Select, toggle, or open choices on the right\n"
        "• B / Menu: Go back or close Settings", "gamecontroller");
    add("guide/hud", "RECOMMENDED LAYOUT", "Controller HUD Preset", "Project Restoration or Wind Waker HD",
        "Enable Controller HUD in VIDEO → HUD and turn on \"Match Controller Buttons to HUD\" for modern console controls:\n\n"
        "• X / Y / R: Equipped Items\n"
        "• ZL: Z-Target\n"
        "• ZR: Shield\n"
        "• Right-Stick Click: C-Up / Navi / First-Person Look\n"
        "• D-Pad: Ocarina, Navi, and extra item slots", "rectangle.inset.filled");
    add("guide/remote", "SIRI REMOTE", "Apple TV Remote Navigation", "Directional pad + Select + Back",
        "You can navigate this entire Settings menu with the Siri Remote:\n\n"
        "• Up / Down / Left / Right: Move selection or change values\n"
        "• Click (Select): Toggle or open choices\n"
        "• Back / Menu: Return to left list or close Settings without exiting the app", "appletvremote.gen4");
    return out;
}

// Build the full Apple TV top-tab & sub-tab catalog
static std::vector<TopTabDef> buildCatalog(Ship::Menu* menu) {
    std::vector<TopTabDef> tabs;

    // SYSTEM
    tabs.push_back({
        "SYSTEM", "SYSTEM, SAVES & TOOLS", "gearshape",
        {
            { "General", "gearshape", [](Ship::Menu* m) {
                std::vector<RowItem> rows;
                appendSidebarWidgets(rows, m, "Settings", "General", "GENERAL", {}, {
                    "Use tvOS Menu",
                    "Menu Theme", "Menu Background Opacity", "Menu Scale",
                    "Menu Controller Navigation", "Allow background inputs", "Cursor Always Visible",
                    "Search In Sidebar", "Search Input Autofocus", "Open App Files Folder",
                    "Change Data Folder", "Sync Saves with iCloud",
                    "Sync Saves Now", "Start File Transfer", "Stop File Transfer"
                });

                // The desktop About column is a single read-only panel, not a list of controls.
                RowItem about;
                about.key = "native/sys/about";
                about.group = "INFORMATION";
                about.title = "About";
                about.kind = RowKind::Info;
                about.symbol = "info.circle";
                for (const auto& row : rows) {
                    if (row.group == "ABOUT" && row.kind == RowKind::Info) {
                        if (!about.tooltip.empty()) about.tooltip += "\n\n";
                        about.tooltip += row.title;
                    }
                }
                std::erase_if(rows, [](const RowItem& row) {
                    return row.group == "ABOUT" && row.kind == RowKind::Info;
                });

                RowItem tvMenu;
                tvMenu.key = "native/sys/tvos_menu";
                tvMenu.group = "MENU";
                tvMenu.title = "Use tvOS Menu";
                tvMenu.kind = RowKind::BoolToggle;
                tvMenu.boolValue = !SOHTVOSSettings_ShouldUseClassicMenu();
                tvMenu.subtitle = tvMenu.boolValue ? "On" : "Off";
                tvMenu.symbol = "macwindow";
                tvMenu.tooltip = "Turn off to use the Classic SOH menu. To switch back, turn on Use tvOS Menu in Settings → General.";
                tvMenu.onToggle = [](bool on) {
                    if (!on) g_classic_requested.store(true, std::memory_order_release);
                };
                rows.insert(rows.begin(), std::move(tvMenu));

                // Game Actions
                RowItem resetGame;
                resetGame.key = "native/sys/reset";
                resetGame.group = "GAME ACTIONS";
                resetGame.title = "Reset Game";
                resetGame.kind = RowKind::Action;
                resetGame.subtitle = "Soft-reset back to boot sequence";
                resetGame.tooltip = "Resets the running Ocarina of Time session. Unsaved progress since your last in-game save will be lost.";
                resetGame.symbol = "arrow.counterclockwise";
                resetGame.requiresConfirm = true;
                resetGame.confirmTitle = "Reset Ship of Harkinian?";
                resetGame.confirmBody = "This soft-resets the current game session back to the boot sequence. Save in-game first if you want to keep your progress.";
                resetGame.confirmButton = "Reset Game";
                resetGame.onAction = []() {
                    auto gui = Ship::Context::GetRawInstance()->GetWindow()->GetGui();
                    if (auto console = std::dynamic_pointer_cast<Ship::ConsoleWindow>(gui->GetGuiWindow("Console"))) {
                        console->Dispatch("reset");
                    }
                    g_close_requested.store(true, std::memory_order_release);
                };
                rows.push_back(std::move(resetGame));
                if (!about.tooltip.empty()) rows.push_back(std::move(about));

                return rows;
            } },
            { "Saves & Transfer", "icloud", [](Ship::Menu*) {
                return buildSavesTransferRows();
            }, true },
            { "Network", "network", [](Ship::Menu* m) {
                std::vector<RowItem> rows;
                appendSidebarWidgets(rows, m, "Network", "Anchor", "ANCHOR");
                appendSidebarWidgets(rows, m, "Network", "Crowd Control", "CROWD CONTROL");
                appendSidebarWidgets(rows, m, "Network", "Sail", "SAIL");
                return rows;
            } },
            { "Dev Tools", "wrench.and.screwdriver", [](Ship::Menu* m) {
                std::vector<RowItem> rows;
                appendSidebarWidgets(rows, m, "Dev Tools", "General", "DEVELOPER TOOLS", {}, {
                    "Popout Menu", "Advance (Hold)"
                });
                return rows;
            } },
        }
    });

    // VIDEO
    tabs.push_back({
        "VIDEO", "VIDEO & DISPLAY", "tv",
        {
            { "Display", "tv", [](Ship::Menu* m) {
                std::vector<RowItem> rows;
                appendSidebarWidgets(rows, m, "Settings", "Graphics", "DISPLAY", {}, { "Toggle Fullscreen", "Windowed Fullscreen", "Allow multi-windows" });
                return rows;
            } },
            { "Visuals", "sparkles", [](Ship::Menu* m) {
                std::vector<RowItem> rows;
                appendSidebarWidgets(rows, m, "Enhancements", "Graphics", "VISUAL ENHANCEMENTS");
                return rows;
            } },
            { "HUD & Alerts", "rectangle.inset.filled", [](Ship::Menu* m) {
                std::vector<RowItem> rows;
                appendControllerHudRows(rows);
                appendSidebarWidgets(rows, m, "Settings", "Notifications", "NOTIFICATIONS");
                appendSidebarWidgets(rows, m, "Enhancements", "Timers", "TIMERS");
                return rows;
            } },
        }
    });

    // AUDIO
    tabs.push_back({
        "AUDIO", "AUDIO & MUSIC", "speaker.wave.2",
        {
            { "Volumes", "speaker.wave.2", [](Ship::Menu* m) {
                std::vector<RowItem> rows;
                appendSidebarWidgets(rows, m, "Settings", "Audio", "VOLUMES");
                return rows;
            } },
        }
    });

    // INPUT
    tabs.push_back({
        "INPUT", "CONTROLS & INPUT", "gamecontroller",
        {
            { "Bindings", "gamecontroller", [](Ship::Menu*) {
                return buildControllerBindingsRows();
            } },
            { "Sticks & Gyro", "dial.medium", [](Ship::Menu*) {
                return buildSticksAndGyroRows();
            } },
            { "Controller HUD", "rectangle.inset.filled", [](Ship::Menu*) {
                std::vector<RowItem> rows;
                appendControllerHudRows(rows);
                return rows;
            } },
            { "Input Viewer", "eye", [](Ship::Menu*) {
                return buildInputViewerRows();
            } },
            { "Guide", "book", [](Ship::Menu*) {
                return buildControlsGuideRows();
            } },
        }
    });

    // GAMEPLAY
    tabs.push_back({
        "GAMEPLAY", "GAMEPLAY ENHANCEMENTS", "figure.run",
        {
            { "Quality of Life", "star", [](Ship::Menu* m) {
                std::vector<RowItem> rows;
                appendSidebarWidgets(rows, m, "Enhancements", "Quality of Life", "QUALITY OF LIFE");
                return rows;
            } },
            { "Items", "shield", [](Ship::Menu* m) {
                std::vector<RowItem> rows;
                appendSidebarWidgets(rows, m, "Enhancements", "Items", "ITEMS");
                return rows;
            } },
            { "Fixes", "checkmark.seal", [](Ship::Menu* m) {
                std::vector<RowItem> rows;
                appendSidebarWidgets(rows, m, "Enhancements", "Fixes", "FIXES");
                return rows;
            } },
            { "Skips & Speed", "forward.fill", [](Ship::Menu* m) {
                std::vector<RowItem> rows;
                appendSidebarWidgets(rows, m, "Enhancements", "Skips & Speed-ups", "SKIPS & SPEED-UPS");
                return rows;
            } },
        }
    });

    // MODES
    tabs.push_back({
        "MODES", "MODES, DIFFICULTY & PRESETS", "flame",
        {
            { "Difficulty", "flame", [](Ship::Menu* m) {
                std::vector<RowItem> rows;
                appendSidebarWidgets(rows, m, "Enhancements", "Difficulty", "DIFFICULTY");
                return rows;
            } },
            { "Minigames", "target", [](Ship::Menu* m) {
                std::vector<RowItem> rows;
                appendSidebarWidgets(rows, m, "Enhancements", "Minigames", "MINIGAMES");
                return rows;
            } },
            { "Extra Modes", "sparkles", [](Ship::Menu* m) {
                std::vector<RowItem> rows;
                appendSidebarWidgets(rows, m, "Enhancements", "Extra Modes", "EXTRA MODES");
                return rows;
            } },
            { "Presets", "slider.horizontal.3", [](Ship::Menu*) {
                return buildPresetsRows();
            } },
        }
    });

    // CHEATS (sub-tabbed cleanly like BlueWake / WWHD!)
    tabs.push_back({
        "CHEATS", "CHEATS", "sparkles",
        {
            { "Resources", "infinity", [](Ship::Menu* m) {
                std::vector<RowItem> rows;
                appendSidebarWidgets(rows, m, "Enhancements", "Cheats", "INFINITE", { "Infinite...", "Items" });
                return rows;
            } },
            { "World & Glitches", "bolt", [](Ship::Menu* m) {
                std::vector<RowItem> rows;
                appendSidebarWidgets(rows, m, "Enhancements", "Cheats", "MISC",
                                     { "Misc", "Glitch Aids", "Despawn Timers", "Speed Modifier" });
                return rows;
            } },
            { "Time & States", "clock", [](Ship::Menu* m) {
                std::vector<RowItem> rows;
                appendSidebarWidgets(rows, m, "Enhancements", "Cheats", "TIME & STATES",
                                     { "Time of Day", "Instant Age Change", "Save States", "Beta Quest" });
                return rows;
            } },
            { "All Cheats", "list.bullet", [](Ship::Menu* m) {
                std::vector<RowItem> rows;
                appendSidebarWidgets(rows, m, "Enhancements", "Cheats", "CHEATS");
                return rows;
            } },
        }
    });

    // MODS
    tabs.push_back({
        "MODS", "MODS & TEXTURE PACKS", "puzzlepiece.extension",
        {
            { "Installed Mods", "puzzlepiece.extension", [](Ship::Menu*) {
                return buildInstalledModsRows();
            } },
        }
    });

    // RANDO
    std::vector<SubTabDef> randoSubs;
    randoSubs.push_back({ "General", "shuffle", [](Ship::Menu* m) {
        std::vector<RowItem> rows;
        appendSidebarWidgets(rows, m, "Randomizer", "General", "RANDOMIZER");
        return rows;
    } });
    // Dynamically collect Randomizer option sidebars registered by option.cpp
    if (menu && menu->GetMenuEntries().contains("Randomizer")) {
        static const std::set<std::string> kSpecialRando = {
            "General", "Starting Items", "Check Locations", "Tricks/Glitches", "Plandomizer",
            "Item Tracker", "Entrance Tracker", "Check Tracker", "Hint Tracker"
        };
        std::vector<std::string> optSidebars;
        for (const auto& s : menu->GetMenuEntries().at("Randomizer").sidebarOrder) {
            if (kSpecialRando.count(s) == 0) optSidebars.push_back(s);
        }
        if (!optSidebars.empty()) {
            randoSubs.push_back({ "Logic & Rules", "checklist", [optSidebars](Ship::Menu* m) {
                std::vector<RowItem> rows;
                for (const auto& sb : optSidebars) {
                    appendSidebarWidgets(rows, m, "Randomizer", sb, sb);
                }
                return rows;
            } });
        }
    }
    randoSubs.push_back({ "Trackers", "map", [](Ship::Menu* m) {
        std::vector<RowItem> rows;
        appendSidebarWidgets(rows, m, "Randomizer", "Item Tracker", "ITEM TRACKER");
        appendSidebarWidgets(rows, m, "Randomizer", "Entrance Tracker", "ENTRANCE TRACKER");
        appendSidebarWidgets(rows, m, "Randomizer", "Check Tracker", "CHECK TRACKER");
        appendSidebarWidgets(rows, m, "Randomizer", "Hint Tracker", "HINT TRACKER");
        return rows;
    } });
    tabs.push_back({ "RANDO", "RANDOMIZER", "shuffle", std::move(randoSubs) });

    return tabs;
}

} // namespace

// MARK: - UIKit Components (matching BlueWake / WWHD tvOS / Dusklight)

@interface SOHMenuBackdrop : UIView
@end
@implementation SOHMenuBackdrop
- (void)drawRect:(CGRect)rect {
    (void)rect;
    CGContextRef ctx = UIGraphicsGetCurrentContext();
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    // Navy to royal blue
    const CGFloat vals[] = { 0.025, 0.075, 0.23, 1.0,  0.045, 0.23, 0.55, 1.0 };
    CGGradientRef grad = CGGradientCreateWithColorComponents(cs, vals, nullptr, 2);
    CGContextDrawLinearGradient(ctx, grad, CGPointZero, CGPointMake(0, self.bounds.size.height), 0);
    CGGradientRelease(grad);
    CGColorSpaceRelease(cs);
}
@end

@interface SOHTogglePill : UIView
@property(nonatomic, strong) UILabel* offLabel;
@property(nonatomic, strong) UILabel* onLabel;
- (void)setOn:(BOOL)on;
@end
@implementation SOHTogglePill
- (instancetype)initWithFrame:(CGRect)frame {
    if ((self = [super initWithFrame:frame])) {
        self.layer.cornerRadius = 7;
        self.layer.borderWidth = 1;
        self.layer.borderColor = [tvPaper() colorWithAlphaComponent:0.25].CGColor;
        self.offLabel = [UILabel new];
        self.onLabel = [UILabel new];
        for (UILabel* l in @[ self.offLabel, self.onLabel ]) {
            l.font = [UIFont systemFontOfSize:17 weight:UIFontWeightSemibold];
            l.textAlignment = NSTextAlignmentCenter;
            l.layer.cornerRadius = 5;
            l.clipsToBounds = YES;
            [self addSubview:l];
        }
        self.offLabel.text = @"OFF";
        self.onLabel.text = @"ON";
    }
    return self;
}
- (void)layoutSubviews {
    [super layoutSubviews];
    CGFloat half = self.bounds.size.width / 2.0;
    self.offLabel.frame = CGRectMake(3, 3, half - 4, self.bounds.size.height - 6);
    self.onLabel.frame = CGRectMake(half + 1, 3, half - 4, self.bounds.size.height - 6);
}
- (void)setOn:(BOOL)on {
    self.offLabel.backgroundColor = !on ? [tvPaper() colorWithAlphaComponent:0.18] : UIColor.clearColor;
    self.offLabel.textColor = !on ? tvPaper() : [tvPaper() colorWithAlphaComponent:0.38];
    self.onLabel.backgroundColor = on ? tvActiveBlue() : UIColor.clearColor;
    self.onLabel.textColor = on ? UIColor.whiteColor : [tvPaper() colorWithAlphaComponent:0.38];
}
@end

@interface SOHSettingsRowCell : UITableViewCell
@property(nonatomic, strong) UILabel* groupLabel;
@property(nonatomic, strong) SOHTogglePill* togglePill;
@property(nonatomic) BOOL startsGroup;
@end
@implementation SOHSettingsRowCell
- (instancetype)initWithStyle:(UITableViewCellStyle)style reuseIdentifier:(NSString*)identifier {
    if ((self = [super initWithStyle:style reuseIdentifier:identifier])) {
        self.groupLabel = [UILabel new];
        self.groupLabel.font = [UIFont systemFontOfSize:17 weight:UIFontWeightSemibold];
        self.groupLabel.textColor = tvTrim();
        [self.contentView addSubview:self.groupLabel];
        self.togglePill = [[SOHTogglePill alloc] initWithFrame:CGRectZero];
        self.togglePill.hidden = YES;
        [self.contentView addSubview:self.togglePill];
    }
    return self;
}
- (void)layoutSubviews {
    [super layoutSubviews];
    CGFloat w = self.contentView.bounds.size.width, h = self.contentView.bounds.size.height;
    CGFloat top = self.startsGroup ? 30.0 : 0.0, body = h - top;
    self.groupLabel.frame = CGRectMake(16, 2, w - 32, 24);
    self.groupLabel.hidden = !self.startsGroup;
    self.imageView.frame = CGRectMake(20, top + (body - 28) / 2.0, 28, 28);
    self.imageView.contentMode = UIViewContentModeScaleAspectFit;
    self.togglePill.frame = CGRectMake(w - 136, top + (body - 36) / 2.0, 120, 36);
    if (!self.togglePill.hidden) {
        self.textLabel.frame = CGRectMake(64, top + (body - 34) / 2.0, w - 214, 34);
        self.detailTextLabel.frame = CGRectZero;
    } else if (self.detailTextLabel.text.length) {
        self.textLabel.frame = CGRectMake(64, top + 9, w - 84, 32);
        self.detailTextLabel.frame = CGRectMake(64, top + 41, w - 84, 25);
    } else {
        self.textLabel.frame = CGRectMake(64, top + (body - 34) / 2.0, w - 84, 34);
    }
}
@end

@interface SOHTabButton : UIButton
@end
@implementation SOHTabButton
- (BOOL)canBecomeFocused {
    return NO;
}
@end

@interface SOHSettingsView : UIView
@end
@implementation SOHSettingsView
- (BOOL)canBecomeFirstResponder {
    return YES;
}
- (void)pressesBegan:(NSSet<UIPress*>*)presses withEvent:(UIPressesEvent*)event {
    for (UIPress* p in presses) {
        if (p.type == UIPressTypeMenu) return;
    }
    [super pressesBegan:presses withEvent:event];
}
- (void)pressesEnded:(NSSet<UIPress*>*)presses withEvent:(UIPressesEvent*)event {
    for (UIPress* p in presses) {
        if (p.type == UIPressTypeMenu) return;
    }
    [super pressesEnded:presses withEvent:event];
}
@end

static void sohRevealRow(UITableView* table, NSInteger row) {
    if (row < 0 || row >= [table numberOfRowsInSection:0]) return;
    [table layoutIfNeeded];
    CGRect r = [table rectForRowAtIndexPath:[NSIndexPath indexPathForRow:row inSection:0]];
    r.origin.y -= 12;
    r.size.height += 60;
    [table scrollRectToVisible:r animated:NO];
}

// MARK: - Main Two-Pane Settings Host Controller

@interface SOHTVSettingsHost : GCEventViewController <UITableViewDataSource, UITableViewDelegate> {
    std::vector<TopTabDef> _catalog;
    std::vector<NSInteger> _selectedSubTabs;
    std::vector<RowItem> _rows;
    std::function<bool()> _capturePollFn;
    int _lastButtons;
    int _lastStickDir;
    bool _lastZL;
    bool _lastZR;
}
@property(nonatomic, strong) UIView* panel;
@property(nonatomic, strong) UILabel* heading;
@property(nonatomic, strong) UILabel* headingMeta;
@property(nonatomic, strong) UIStackView* tabBar;
@property(nonatomic, strong) UIStackView* subTabBar;
@property(nonatomic, strong) UITableView* leftTable;
@property(nonatomic, strong) UIView* divider;
@property(nonatomic, strong) UIImageView* detailIcon;
@property(nonatomic, strong) UILabel* detailTitle;
@property(nonatomic, strong) UILabel* detailValue;
@property(nonatomic, strong) UILabel* detailBody;
@property(nonatomic, strong) UITableView* choiceTable;
@property(nonatomic, strong) UILabel* footer;

@property(nonatomic) NSInteger selectedTab;
@property(nonatomic) NSInteger selectedRow;
@property(nonatomic) BOOL detailActive;
@property(nonatomic) NSInteger detailRow;
@property(nonatomic) NSInteger sliderStepLevel; // 0=1x, 1=5x, 2=10x

// In-panel controller binding capture state (never opens an ImGui popup!)
@property(nonatomic) BOOL captureActive;
@property(nonatomic) BOOL captureWaitingRelease;
@property(nonatomic) double captureReadyAt;
@property(nonatomic) double captureDeadline;
@property(nonatomic) int captureLastShownSec;
@property(nonatomic, copy) NSString* captureTargetTitle;

// Confirmation modal state (rendered cleanly in-place, matching BlueWake/WWHD)
@property(nonatomic) BOOL confirmActive;
@property(nonatomic, copy) NSString* confirmTitle;
@property(nonatomic, copy) NSString* confirmBody;
@property(nonatomic, copy) NSString* confirmButton;
@property(nonatomic) NSInteger confirmRow; // 0=Cancel, 1=Confirm
@property(nonatomic, copy) void (^confirmAction)(void);

@property(nonatomic, strong) CADisplayLink* inputLink;
@property(nonatomic, strong) NSTimer* repeatTimer;
@property(nonatomic, strong) NSTimer* liveRefreshTimer;
@property(nonatomic) int heldDir;
@property(nonatomic) double repeatAfter;

- (void)reloadCatalogAndRows:(BOOL)preserveKey;
- (void)handleInput:(SOHSettingsInput)action;
- (void)setHeldDirection:(int)dir;
- (void)startPolling;
- (void)stopPolling;
- (void)beginCaptureForTitle:(NSString*)title pollFn:(std::function<bool()>)pollFn;
- (void)finishCaptureWithReload:(BOOL)reload;
@end

static UIWindow* g_settings_window = nil;
static UIWindow* g_prev_key_window = nil;
static SOHTVSettingsHost* g_host_vc = nil;

@implementation SOHTVSettingsHost

- (void)loadView {
    self.controllerUserInteractionEnabled = NO;
    self.view = [SOHSettingsView new];
    self.view.backgroundColor = [UIColor colorWithWhite:0 alpha:0.64];

    self.panel = [SOHMenuBackdrop new];
    self.panel.layer.cornerRadius = 18;
    self.panel.clipsToBounds = YES;
    self.panel.layer.borderWidth = 2;
    self.panel.layer.borderColor = [tvTrim() colorWithAlphaComponent:0.65].CGColor;
    [self.view addSubview:self.panel];

    self.heading = [UILabel new];
    self.heading.font = [UIFont systemFontOfSize:25 weight:UIFontWeightSemibold];
    self.heading.textColor = tvPaper();
    self.heading.text = @"SHIP OF HARKINIAN  /  SETTINGS";
    [self.panel addSubview:self.heading];

    self.headingMeta = [UILabel new];
    self.headingMeta.font = [UIFont systemFontOfSize:18 weight:UIFontWeightMedium];
    self.headingMeta.textColor = [tvTrim() colorWithAlphaComponent:0.88];
    self.headingMeta.textAlignment = NSTextAlignmentRight;
    [self.panel addSubview:self.headingMeta];

    self.tabBar = [UIStackView new];
    self.tabBar.axis = UILayoutConstraintAxisHorizontal;
    self.tabBar.distribution = UIStackViewDistributionFillEqually;
    self.tabBar.spacing = 4;
    [self.panel addSubview:self.tabBar];

    self.subTabBar = [UIStackView new];
    self.subTabBar.axis = UILayoutConstraintAxisHorizontal;
    self.subTabBar.distribution = UIStackViewDistributionFillEqually;
    self.subTabBar.spacing = 6;
    [self.panel addSubview:self.subTabBar];

    self.leftTable = [[UITableView alloc] initWithFrame:CGRectZero style:UITableViewStylePlain];
    self.leftTable.backgroundColor = UIColor.clearColor;
    self.leftTable.backgroundView = nil;
    self.leftTable.contentInset = UIEdgeInsetsMake(5, 8, 72, 8);
    self.leftTable.dataSource = self;
    self.leftTable.delegate = self;
    [self.panel addSubview:self.leftTable];

    self.divider = [UIView new];
    self.divider.backgroundColor = [tvTrim() colorWithAlphaComponent:0.28];
    [self.panel addSubview:self.divider];

    self.detailIcon = [UIImageView new];
    self.detailIcon.contentMode = UIViewContentModeScaleAspectFit;
    self.detailIcon.tintColor = tvTrim();
    [self.panel addSubview:self.detailIcon];

    self.detailTitle = [UILabel new];
    self.detailTitle.font = [UIFont systemFontOfSize:34 weight:UIFontWeightSemibold];
    self.detailTitle.textColor = tvPaper();
    self.detailTitle.numberOfLines = 3;
    self.detailTitle.adjustsFontSizeToFitWidth = YES;
    self.detailTitle.minimumScaleFactor = 0.72;
    [self.panel addSubview:self.detailTitle];

    self.detailValue = [UILabel new];
    self.detailValue.font = [UIFont systemFontOfSize:26 weight:UIFontWeightMedium];
    self.detailValue.textColor = tvTrim();
    self.detailValue.numberOfLines = 2;
    self.detailValue.adjustsFontSizeToFitWidth = YES;
    self.detailValue.minimumScaleFactor = 0.75;
    [self.panel addSubview:self.detailValue];

    self.detailBody = [UILabel new];
    self.detailBody.font = [UIFont systemFontOfSize:22];
    self.detailBody.textColor = [tvPaper() colorWithAlphaComponent:0.90];
    self.detailBody.numberOfLines = 0;
    [self.panel addSubview:self.detailBody];

    self.choiceTable = [[UITableView alloc] initWithFrame:CGRectZero style:UITableViewStylePlain];
    self.choiceTable.backgroundColor = UIColor.clearColor;
    self.choiceTable.backgroundView = nil;
    self.choiceTable.contentInset = UIEdgeInsetsMake(0, 0, 56, 0);
    self.choiceTable.rowHeight = 52;
    self.choiceTable.dataSource = self;
    self.choiceTable.delegate = self;
    [self.panel addSubview:self.choiceTable];

    self.footer = [UILabel new];
    self.footer.font = [UIFont systemFontOfSize:18];
    self.footer.textColor = [tvPaper() colorWithAlphaComponent:0.85];
    [self.panel addSubview:self.footer];

    [self rebuildTopTabs];
    [self reloadCatalogAndRows:NO];
}

- (void)viewDidAppear:(BOOL)animated {
    [super viewDidAppear:animated];
    [self.view becomeFirstResponder];
}

- (void)rebuildTopTabs {
    _catalog = buildCatalog(g_soh_menu);
    if (_selectedSubTabs.size() != _catalog.size()) {
        _selectedSubTabs.assign(_catalog.size(), 0);
    }
    for (UIView* v in [self.tabBar.arrangedSubviews copy]) {
        [self.tabBar removeArrangedSubview:v];
        [v removeFromSuperview];
    }
    for (size_t i = 0; i < _catalog.size(); ++i) {
        UIButton* b = [SOHTabButton buttonWithType:UIButtonTypeCustom];
        b.tag = (NSInteger)i;
        [b setTitle:@(_catalog[i].shortLabel.c_str()) forState:UIControlStateNormal];
        b.titleLabel.font = [UIFont systemFontOfSize:18 weight:UIFontWeightSemibold];
        b.titleLabel.adjustsFontSizeToFitWidth = YES;
        b.titleLabel.minimumScaleFactor = 0.72;
        [self.tabBar addArrangedSubview:b];
    }
    [self rebuildSubTabs];
}

- (void)rebuildSubTabs {
    for (UIView* v in [self.subTabBar.arrangedSubviews copy]) {
        [self.subTabBar removeArrangedSubview:v];
        [v removeFromSuperview];
    }
    if (self.selectedTab < 0 || self.selectedTab >= (NSInteger)_catalog.size()) return;
    const auto& subs = _catalog[self.selectedTab].subTabs;
    for (size_t i = 0; i < subs.size(); ++i) {
        UIButton* b = [SOHTabButton buttonWithType:UIButtonTypeCustom];
        b.tag = (NSInteger)i;
        [b setTitle:[@"  " stringByAppendingString:@(subs[i].title.c_str())] forState:UIControlStateNormal];
        b.titleLabel.font = [UIFont systemFontOfSize:18 weight:UIFontWeightSemibold];
        b.titleLabel.adjustsFontSizeToFitWidth = YES;
        b.titleLabel.minimumScaleFactor = 0.72;
        UIImageSymbolConfiguration* cfg = [UIImageSymbolConfiguration configurationWithPointSize:17 weight:UIImageSymbolWeightSemibold];
        UIImage* sym = [UIImage systemImageNamed:@(subs[i].symbol.c_str()) withConfiguration:cfg];
        if (sym) [b setImage:sym forState:UIControlStateNormal];
        [self.subTabBar addArrangedSubview:b];
    }
    [self styleTabs];
}

- (BOOL)hasSubTabs {
    if (self.selectedTab < 0 || self.selectedTab >= (NSInteger)_catalog.size()) return NO;
    return _catalog[self.selectedTab].subTabs.size() > 1;
}

- (NSInteger)currentSubTabIndex {
    if (self.selectedTab < 0 || self.selectedTab >= (NSInteger)_catalog.size()) return 0;
    const auto& subs = _catalog[self.selectedTab].subTabs;
    if (subs.empty()) return 0;
    NSInteger idx = _selectedSubTabs[self.selectedTab];
    return std::clamp<NSInteger>(idx, 0, (NSInteger)subs.size() - 1);
}

- (void)styleTabs {
    for (UIButton* b in self.tabBar.arrangedSubviews) {
        BOOL sel = (b.tag == self.selectedTab);
        [b setTitleColor:sel ? tvTrim() : [tvPaper() colorWithAlphaComponent:0.72] forState:UIControlStateNormal];
        b.backgroundColor = sel ? [tvTrim() colorWithAlphaComponent:0.13] : UIColor.clearColor;
        b.layer.cornerRadius = 7;
        b.layer.borderWidth = sel ? 1.5 : 0;
        b.layer.borderColor = tvTrim().CGColor;
    }
    NSInteger curSub = [self currentSubTabIndex];
    for (UIButton* b in self.subTabBar.arrangedSubviews) {
        BOOL sel = (b.tag == curSub);
        UIColor* col = sel ? tvTrim() : [tvPaper() colorWithAlphaComponent:0.82];
        [b setTitleColor:col forState:UIControlStateNormal];
        b.tintColor = col;
        b.backgroundColor = sel ? [tvTrim() colorWithAlphaComponent:0.13] : [UIColor colorWithWhite:1 alpha:0.03];
        b.layer.cornerRadius = 6;
        b.layer.borderWidth = sel ? 1.25 : 0;
        b.layer.borderColor = tvTrim().CGColor;
    }
}

- (BOOL)rowStartsGroup:(NSInteger)row {
    if (self.confirmActive || row < 0 || row >= (NSInteger)_rows.size()) return NO;
    const std::string& g = _rows[row].group;
    if (g.empty()) return NO;
    return (row == 0) || (_rows[row - 1].group != g);
}

- (const RowItem*)currentRowItem {
    if (self.confirmActive || self.selectedRow < 0 || self.selectedRow >= (NSInteger)_rows.size()) return nullptr;
    return &_rows[self.selectedRow];
}

- (BOOL)hasRightChoicesForCurrentRow {
    if (self.confirmActive || self.captureActive) return NO;
    const RowItem* r = [self currentRowItem];
    if (!r || r->disabled) return NO;
    return r->kind == RowKind::ComboChoice || r->kind == RowKind::IntSlider ||
           r->kind == RowKind::FloatSlider || (r->kind == RowKind::ActionList && !r->actionOptions.empty());
}

- (void)reloadCatalogAndRows:(BOOL)preserveKey {
    if (_catalog.empty()) [self rebuildTopTabs];
    if (g_soh_menu) g_soh_menu->RefreshDisabledMap();

    std::string prevKey;
    if (preserveKey && self.selectedRow >= 0 && self.selectedRow < (NSInteger)_rows.size()) {
        prevKey = _rows[self.selectedRow].key;
    }

    _rows.clear();
    if (self.selectedTab >= 0 && self.selectedTab < (NSInteger)_catalog.size()) {
        const auto& tab = _catalog[self.selectedTab];
        NSInteger sub = [self currentSubTabIndex];
        if (sub >= 0 && sub < (NSInteger)tab.subTabs.size()) {
            _rows = tab.subTabs[sub].builder(g_soh_menu);
        }
    }

    if (preserveKey && !prevKey.empty()) {
        for (size_t i = 0; i < _rows.size(); ++i) {
            if (_rows[i].key == prevKey) {
                self.selectedRow = (NSInteger)i;
                break;
            }
        }
    }
    if (_rows.empty()) {
        self.selectedRow = 0;
        self.detailActive = NO;
    } else {
        self.selectedRow = std::clamp<NSInteger>(self.selectedRow, 0, (NSInteger)_rows.size() - 1);
    }
    if (![self hasRightChoicesForCurrentRow]) {
        self.detailActive = NO;
    } else if (!self.detailActive) {
        const RowItem* r = [self currentRowItem];
        if (r && r->kind == RowKind::ComboChoice) {
            self.detailRow = r->selectedChoiceIndex;
        } else {
            self.detailRow = 0;
        }
    } else {
        NSInteger maxChoices = [self tableView:self.choiceTable numberOfRowsInSection:0];
        if (maxChoices > 0) {
            self.detailRow = std::clamp<NSInteger>(self.detailRow, 0, maxChoices - 1);
        } else {
            self.detailActive = NO;
            self.detailRow = 0;
        }
    }

    [self styleTabs];
    [self.leftTable reloadData];
    [self updateDetailPane];
}

- (void)updateDetailPane {
    if (self.selectedTab >= 0 && self.selectedTab < (NSInteger)_catalog.size()) {
        const auto& tab = _catalog[self.selectedTab];
        NSInteger sub = [self currentSubTabIndex];
        NSString* subTitle = (sub < (NSInteger)tab.subTabs.size()) ? @(tab.subTabs[sub].title.c_str()) : @"";
        self.headingMeta.text = [NSString stringWithFormat:@"%@  •  %zu %@",
                                 subTitle, _rows.size(), _rows.size() == 1 ? @"item" : @"items"];
    }

    UIImageSymbolConfiguration* bigCfg = [UIImageSymbolConfiguration configurationWithPointSize:52 weight:UIImageSymbolWeightMedium];

    if (self.captureActive) {
        self.detailIcon.image = [UIImage systemImageNamed:@"gamecontroller.fill" withConfiguration:bigCfg];
        self.detailIcon.tintColor = tvTrim();
        self.detailTitle.text = [NSString stringWithFormat:@"Bind: %@", self.captureTargetTitle ?: @"Input"];
        int remaining = std::max(1, (int)std::ceil(self.captureDeadline - CACurrentMediaTime()));
        self.detailValue.textColor = tvTrim();
        self.detailValue.text = self.captureWaitingRelease
            ? @"Release all controller buttons..."
            : [NSString stringWithFormat:@"Listening for input... (%ds)", remaining];
        self.detailBody.text = self.captureWaitingRelease
            ? @"Release your current button press, then press the new button, trigger, or stick direction you want to assign."
            : @"Press any button, trigger, D-Pad direction, or analog stick direction on your controller.\n\nWait for the countdown or press Menu on the Siri Remote to cancel.";
        [self.choiceTable reloadData];
        [self.view setNeedsLayout];
        return;
    }

    if (self.confirmActive) {
        self.detailIcon.image = [UIImage systemImageNamed:@"exclamationmark.triangle" withConfiguration:bigCfg];
        self.detailIcon.tintColor = tvTrim();
        self.detailTitle.text = self.confirmTitle ?: @"Confirm Action";
        self.detailValue.text = @"Choose Cancel or confirm on the left.";
        self.detailValue.textColor = tvTrim();
        self.detailBody.text = self.confirmBody ?: @"";
        [self.choiceTable reloadData];
        [self.view setNeedsLayout];
        return;
    }

    const RowItem* r = [self currentRowItem];
    if (!r) {
        self.detailIcon.image = [UIImage systemImageNamed:@"slider.horizontal.3" withConfiguration:bigCfg];
        self.detailTitle.text = @"No Options";
        self.detailValue.text = @"";
        self.detailBody.text = @"No settings are currently available in this section.";
        [self.choiceTable reloadData];
        [self.view setNeedsLayout];
        return;
    }

    self.detailIcon.image = [UIImage systemImageNamed:@(r->symbol.c_str()) withConfiguration:bigCfg];
    self.detailIcon.tintColor = r->disabled ? tvWarnAmber() : tvTrim();
    self.detailTitle.text = @(r->title.c_str());

    if (r->disabled) {
        self.detailValue.text = @"Unavailable";
        self.detailValue.textColor = tvWarnAmber();
    } else {
        self.detailValue.textColor = tvTrim();
        if (r->kind == RowKind::BoolToggle || r->kind == RowKind::WindowToggle) {
            self.detailValue.text = r->boolValue ? @"On" : @"Off";
        } else {
            self.detailValue.text = @(r->subtitle.c_str());
        }
    }

    std::string body = r->tooltip;
    if (r->disabled && !r->disabledReason.empty()) {
        body = r->disabledReason + (body.empty() ? "" : ("\n\n" + body));
    } else if (body.empty()) {
        if (r->kind == RowKind::BoolToggle || r->kind == RowKind::WindowToggle) {
            body = "Changes are saved automatically and apply right away.";
        } else if (r->kind == RowKind::ComboChoice) {
            body = "Press A or Right to choose from the options below.";
        } else if (r->kind == RowKind::ActionList) {
            body = "Press A or Right to view available actions below.";
        } else if (r->kind == RowKind::IntSlider || r->kind == RowKind::FloatSlider) {
            body = "Use Left / Right to adjust directly, or press A to fine-tune and reset on the right.";
        }
    }

    if (!r->disabled) {
        if (r->kind == RowKind::BoolToggle || r->kind == RowKind::WindowToggle) {
            body += "\n\nLeft: Off  ·  Right: On  ·  A: Toggle";
        } else if (r->kind == RowKind::ComboChoice) {
            body += "\n\nA / Right: Choose below  ·  B: Return";
        } else if (r->kind == RowKind::ActionList) {
            body += "\n\nA / Right: Edit actions below  ·  B: Return";
        } else if (r->kind == RowKind::IntSlider || r->kind == RowKind::FloatSlider) {
            body += "\n\nLeft / Right: Adjust  ·  A: Precision / Reset";
        }
    }

    self.detailBody.text = @(body.c_str());
    [self.choiceTable reloadData];
    [self.view setNeedsLayout];
}

- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    CGSize sz = self.view.bounds.size;
    self.panel.frame = CGRectInset(self.view.bounds, std::min<CGFloat>(80, sz.width * 0.045), std::min<CGFloat>(55, sz.height * 0.06));
    CGFloat w = self.panel.bounds.size.width;
    CGFloat h = self.panel.bounds.size.height;

    self.heading.frame = CGRectMake(32, 16, w * 0.62, 42);
    self.headingMeta.frame = CGRectMake(w * 0.62, 18, w * 0.38 - 32, 38);
    self.tabBar.frame = CGRectMake(20, 66, w - 40, 58);

    BOOL subTabs = [self hasSubTabs];
    self.subTabBar.hidden = !subTabs;
    self.subTabBar.frame = CGRectMake(24, 134, w - 48, 46);

    CGFloat top = subTabs ? 196 : 142;
    CGFloat bottom = h - 62;
    CGFloat leftW = (w - 100) * 0.52;

    self.leftTable.frame = CGRectMake(24, top, leftW, bottom - top);
    self.divider.frame = CGRectMake(leftW + 48, top, 1, bottom - top - 14);

    CGFloat x = leftW + 82;
    CGFloat rightW = w - x - 36;
    self.detailIcon.frame = CGRectMake(x, top + 16, 72, 72);
    self.detailTitle.frame = CGRectMake(x + 92, top + 8, rightW - 92, 92);

    BOOL hasChoices = [self hasRightChoicesForCurrentRow];
    self.choiceTable.hidden = !hasChoices;

    if (hasChoices) {
        self.detailValue.frame = CGRectMake(x, top + 112, rightW, 40);
        self.detailBody.numberOfLines = 5;
        self.detailBody.font = [UIFont systemFontOfSize:20];
        CGFloat maxBodyH = 128;
        CGSize fit = [self.detailBody sizeThatFits:CGSizeMake(rightW, maxBodyH)];
        CGFloat bodyH = std::min(maxBodyH, fit.height);
        self.detailBody.frame = CGRectMake(x, top + 160, rightW, bodyH);
        CGFloat tableTop = top + 172 + bodyH;
        self.choiceTable.frame = CGRectMake(x, tableTop, rightW, std::max<CGFloat>(64, bottom - tableTop - 8));
    } else {
        self.detailValue.frame = CGRectMake(x, top + 118, rightW, 64);
        self.detailBody.numberOfLines = 0;
        self.detailBody.font = [UIFont systemFontOfSize:23];
        CGFloat maxBodyH = std::max<CGFloat>(100, bottom - top - 205);
        CGSize fit = [self.detailBody sizeThatFits:CGSizeMake(rightW, maxBodyH)];
        self.detailBody.frame = CGRectMake(x, top + 194, rightW, std::min(maxBodyH, fit.height));
    }

    if (self.captureActive) {
        self.footer.text = @"Press any button, trigger, or stick direction on your controller to bind     Menu (Siri Remote): cancel";
    } else if (self.confirmActive) {
        self.footer.text = @"↑ / ↓: Cancel or Confirm     A: confirm     B: cancel     Minus: close";
    } else if (self.detailActive) {
        const RowItem* r = [self currentRowItem];
        if (r && (r->kind == RowKind::IntSlider || r->kind == RowKind::FloatSlider)) {
            self.footer.text = @"↑ / ↓: select control     ← / →: adjust     A: apply / reset     B: return to list     Minus: close";
        } else {
            self.footer.text = @"↑ / ↓: choices     A: apply choice     B: return to list     L / R: tabs     Minus: close";
        }
    } else if (subTabs) {
        self.footer.text = @"L / R: tabs     ZL / ZR: sub-tabs     D-pad / stick: navigate     ← / →: change     A: select     B / Minus: close";
    } else {
        self.footer.text = @"L / R: tabs     ZL / ZR: page scroll     D-pad / stick: navigate     ← / →: change     A: select     B / Minus: close";
    }
    self.footer.frame = CGRectMake(32, h - 52, w - 64, 36);
}

// MARK: - UITableViewDataSource / Delegate

- (NSInteger)tableView:(UITableView*)table numberOfRowsInSection:(NSInteger)section {
    (void)section;
    if (table == self.leftTable) {
        return self.confirmActive ? 2 : (NSInteger)_rows.size();
    }
    const RowItem* r = [self currentRowItem];
    if (!r || r->disabled) return 0;
    if (r->kind == RowKind::ComboChoice) return (NSInteger)r->choiceLabels.size();
    if (r->kind == RowKind::ActionList) return (NSInteger)r->actionOptions.size();
    if (r->kind == RowKind::IntSlider || r->kind == RowKind::FloatSlider) return 3; // Value, Step, Reset
    return 0;
}

- (CGFloat)tableView:(UITableView*)table heightForRowAtIndexPath:(NSIndexPath*)indexPath {
    if (table == self.leftTable) {
        if (self.confirmActive) return 76;
        return [self rowStartsGroup:indexPath.row] ? 106 : 76;
    }
    return 54;
}

- (BOOL)tableView:(UITableView*)table canFocusRowAtIndexPath:(NSIndexPath*)indexPath {
    (void)table;
    (void)indexPath;
    return NO;
}

- (UITableViewCell*)tableView:(UITableView*)table cellForRowAtIndexPath:(NSIndexPath*)indexPath {
    if (table == self.leftTable) {
        SOHSettingsRowCell* cell = [table dequeueReusableCellWithIdentifier:@"leftRow"];
        if (!cell) cell = [[SOHSettingsRowCell alloc] initWithStyle:UITableViewCellStyleSubtitle reuseIdentifier:@"leftRow"];
        cell.selectionStyle = UITableViewCellSelectionStyleNone;
        cell.textLabel.font = [UIFont systemFontOfSize:24 weight:UIFontWeightMedium];
        cell.textLabel.adjustsFontSizeToFitWidth = YES;
        cell.textLabel.minimumScaleFactor = 0.78;
        cell.detailTextLabel.font = [UIFont systemFontOfSize:18];
        cell.detailTextLabel.numberOfLines = 1;

        if (self.confirmActive) {
            cell.startsGroup = NO;
            cell.groupLabel.text = @"";
            cell.togglePill.hidden = YES;
            BOOL sel = (indexPath.row == self.confirmRow);
            cell.textLabel.text = (indexPath.row == 0) ? @"Cancel" : (self.confirmButton ?: @"Confirm");
            cell.textLabel.textColor = (indexPath.row == 1 && sel) ? tvTrim() : tvPaper();
            cell.detailTextLabel.text = nil;
            cell.imageView.image = [UIImage systemImageNamed:(indexPath.row == 0) ? @"xmark.circle" : @"checkmark.circle"];
            cell.imageView.tintColor = sel ? tvTrim() : [tvPaper() colorWithAlphaComponent:0.75];

            UIBackgroundConfiguration* bg = [UIBackgroundConfiguration clearConfiguration];
            bg.backgroundColor = sel ? [tvTrim() colorWithAlphaComponent:0.16] : [UIColor colorWithWhite:1 alpha:0.03];
            bg.strokeColor = sel ? tvTrim() : UIColor.clearColor;
            bg.strokeWidth = sel ? 2 : 0;
            bg.backgroundInsets = NSDirectionalEdgeInsetsMake(5, 0, 5, 0);
            bg.cornerRadius = 7;
            cell.backgroundConfiguration = bg;
            return cell;
        }

        const auto& item = _rows[indexPath.row];
        cell.startsGroup = [self rowStartsGroup:indexPath.row];
        cell.groupLabel.text = @(item.group.c_str());
        BOOL sel = (indexPath.row == self.selectedRow && !self.detailActive);
        cell.textLabel.text = @(item.title.c_str());
        cell.textLabel.textColor = item.disabled ? [tvPaper() colorWithAlphaComponent:0.42] : tvPaper();
        cell.detailTextLabel.textColor = item.disabled ? [tvWarnAmber() colorWithAlphaComponent:0.65] : [tvPaper() colorWithAlphaComponent:0.74];

        BOOL isToggle = (item.kind == RowKind::BoolToggle || item.kind == RowKind::WindowToggle) && !item.disabled;
        cell.togglePill.hidden = !isToggle;
        if (isToggle) {
            [cell.togglePill setOn:item.boolValue];
            cell.detailTextLabel.text = nil;
        } else {
            cell.detailTextLabel.text = item.disabled ? @"Unavailable" : @(item.subtitle.c_str());
        }

        cell.imageView.image = [UIImage systemImageNamed:@(item.symbol.c_str())];
        cell.imageView.tintColor = item.disabled ? [tvPaper() colorWithAlphaComponent:0.35]
                                                 : (sel ? tvTrim() : [tvPaper() colorWithAlphaComponent:0.75]);

        UIBackgroundConfiguration* bg = [UIBackgroundConfiguration clearConfiguration];
        bg.backgroundColor = sel ? [tvTrim() colorWithAlphaComponent:0.16] : [UIColor colorWithWhite:1 alpha:0.025];
        bg.strokeColor = sel ? tvTrim() : UIColor.clearColor;
        bg.strokeWidth = sel ? 2 : 0;
        bg.backgroundInsets = NSDirectionalEdgeInsetsMake(cell.startsGroup ? 32 : 5, 0, 5, 0);
        bg.cornerRadius = 7;
        cell.backgroundConfiguration = bg;
        return cell;
    }

    // Right-pane choice / slider adjuster table
    SOHSettingsRowCell* cell = [table dequeueReusableCellWithIdentifier:@"rightRow"];
    if (!cell) cell = [[SOHSettingsRowCell alloc] initWithStyle:UITableViewCellStyleSubtitle reuseIdentifier:@"rightRow"];
    cell.startsGroup = NO;
    cell.groupLabel.text = @"";
    cell.togglePill.hidden = YES;
    cell.detailTextLabel.text = nil;
    cell.selectionStyle = UITableViewCellSelectionStyleNone;
    cell.textLabel.font = [UIFont systemFontOfSize:22 weight:UIFontWeightMedium];
    cell.textLabel.adjustsFontSizeToFitWidth = YES;
    cell.textLabel.minimumScaleFactor = 0.72;
    cell.imageView.image = nil;

    const RowItem* r = [self currentRowItem];
    BOOL sel = (self.detailActive && indexPath.row == self.detailRow);
    BOOL isCurrent = NO;
    BOOL isDestructive = NO;

    if (r && r->kind == RowKind::ComboChoice && indexPath.row < (NSInteger)r->choiceLabels.size()) {
        cell.textLabel.text = @(r->choiceLabels[indexPath.row].c_str());
        isCurrent = (indexPath.row == r->selectedChoiceIndex);
    } else if (r && r->kind == RowKind::ActionList && indexPath.row < (NSInteger)r->actionOptions.size()) {
        const auto& act = r->actionOptions[indexPath.row];
        cell.textLabel.text = @(act.label.c_str());
        isDestructive = act.destructive ? YES : NO;
    } else if (r && (r->kind == RowKind::IntSlider || r->kind == RowKind::FloatSlider)) {
        if (indexPath.row == 0) {
            std::string valText = (r->kind == RowKind::IntSlider) ? r->intFormatter(r->intValue) : r->floatFormatter(r->floatValue);
            cell.textLabel.text = [NSString stringWithFormat:@"Value: %s   ← / →", valText.c_str()];
        } else if (indexPath.row == 1) {
            static NSArray<NSString*>* kStepLabels = @[ @"Fine (1×)", @"Medium (5×)", @"Coarse (10×)" ];
            NSInteger lvl = std::clamp<NSInteger>(self.sliderStepLevel, 0, 2);
            cell.textLabel.text = [NSString stringWithFormat:@"Step Size: %@   ← / →", kStepLabels[lvl]];
        } else {
            std::string defText = (r->kind == RowKind::IntSlider) ? r->intFormatter(r->intDefault) : r->floatFormatter(r->floatDefault);
            cell.textLabel.text = [NSString stringWithFormat:@"Reset to Default (%s)", defText.c_str()];
        }
    }

    cell.textLabel.textColor = sel ? (isDestructive ? tvWarnAmber() : tvTrim())
                                   : (isDestructive ? [tvWarnAmber() colorWithAlphaComponent:0.86] : tvPaper());
    cell.accessoryType = isCurrent ? UITableViewCellAccessoryCheckmark : UITableViewCellAccessoryNone;
    cell.tintColor = tvTrim();

    UIBackgroundConfiguration* bg = [UIBackgroundConfiguration clearConfiguration];
    bg.backgroundColor = sel ? [tvTrim() colorWithAlphaComponent:0.16] : [UIColor colorWithWhite:1 alpha:0.035];
    bg.strokeColor = sel ? tvTrim() : UIColor.clearColor;
    bg.strokeWidth = sel ? 2 : 0;
    bg.cornerRadius = 6;
    bg.backgroundInsets = NSDirectionalEdgeInsetsMake(2, 0, 2, 0);
    cell.backgroundConfiguration = bg;
    return cell;
}

// MARK: - Slider & Choice Mutation Helpers

- (int)stepMultiplier {
    static const int kMult[] = { 1, 5, 10 };
    return kMult[std::clamp<NSInteger>(self.sliderStepLevel, 0, 2)];
}

- (void)nudgeSlider:(const RowItem&)r direction:(int)dir {
    int mult = [self stepMultiplier];
    if (r.kind == RowKind::IntSlider && r.onSetInt) {
        int32_t step = std::max<int32_t>(1, r.intStep * mult);
        int32_t next = std::clamp(r.intValue + dir * step, r.intMin, r.intMax);
        if (next != r.intValue) {
            r.onSetInt(next);
            [self reloadCatalogAndRows:YES];
        }
    } else if (r.kind == RowKind::FloatSlider && r.onSetFloat) {
        float step = r.floatStep * static_cast<float>(mult);
        float next = std::clamp(r.floatValue + dir * step, r.floatMin, r.floatMax);
        // Round cleanly to avoid floating-point drift
        next = std::round(next / r.floatStep) * r.floatStep;
        next = std::clamp(next, r.floatMin, r.floatMax);
        if (std::fabs(next - r.floatValue) > 1e-5f) {
            r.onSetFloat(next);
            [self reloadCatalogAndRows:YES];
        }
    }
}

- (void)beginConfirmWithTitle:(NSString*)title body:(NSString*)body button:(NSString*)btn action:(void (^)(void))act {
    self.confirmActive = YES;
    self.confirmRow = 0; // Default to Cancel for safety
    self.confirmTitle = title;
    self.confirmBody = body;
    self.confirmButton = btn;
    self.confirmAction = act;
    [self.leftTable reloadData];
    [self updateDetailPane];
}

- (void)beginConfirmForRow:(const RowItem&)r {
    auto fn = r.onAction;
    [self beginConfirmWithTitle:@(r.confirmTitle.c_str())
                           body:@(r.confirmBody.c_str())
                         button:@(r.confirmButton.c_str())
                         action:^{ if (fn) fn(); }];
}

- (void)beginCaptureForTitle:(NSString*)title pollFn:(std::function<bool()>)pollFn {
    [self setHeldDirection:0];
    _capturePollFn = std::move(pollFn);
    self.captureTargetTitle = title;
    self.captureActive = YES;
    self.captureWaitingRelease = YES;
    const double now = CACurrentMediaTime();
    self.captureReadyAt = now + 0.16;
    self.captureDeadline = now + 6.0;
    self.captureLastShownSec = 6;
    g_capturing_input.store(true, std::memory_order_release);
    [self updateDetailPane];
}

- (void)snapshotCurrentControllerState {
    int buttons = 0;
    int stickDir = 0;
    bool zl = false, zr = false;
    for (GCController* c in GCController.controllers) {
        if (GCExtendedGamepad* g = c.extendedGamepad) {
            if (g.dpad.up.pressed) buttons |= 1;
            if (g.dpad.down.pressed) buttons |= 2;
            if (g.dpad.left.pressed) buttons |= 4;
            if (g.dpad.right.pressed) buttons |= 8;
            if (g.buttonA.pressed) buttons |= 16;
            if (g.buttonB.pressed) buttons |= 32;
            if (g.leftShoulder.pressed) buttons |= 64;
            if (g.rightShoulder.pressed) buttons |= 128;
            if (g.leftTrigger.value > 0.55f) zl = true;
            if (g.rightTrigger.value > 0.55f) zr = true;
            float sx = g.leftThumbstick.xAxis.value;
            float sy = g.leftThumbstick.yAxis.value;
            if (std::fabs(sy) >= std::fabs(sx)) {
                if (sy > 0.55f) stickDir = 1;
                else if (sy < -0.55f) stickDir = 2;
            } else {
                if (sx < -0.55f) stickDir = 3;
                else if (sx > 0.55f) stickDir = 4;
            }
        }
    }
    _lastButtons = buttons;
    _lastStickDir = stickDir;
    _lastZL = zl;
    _lastZR = zr;
}

- (void)finishCaptureWithReload:(BOOL)reload {
    self.captureActive = NO;
    self.captureWaitingRelease = NO;
    _capturePollFn = nullptr;
    g_capturing_input.store(false, std::memory_order_release);
    [self snapshotCurrentControllerState];
    if (reload) {
        [self reloadCatalogAndRows:YES];
    } else {
        [self updateDetailPane];
    }
}

// MARK: - Input Dispatch

- (void)switchTab:(NSInteger)delta {
    if (_catalog.empty() || !delta) return;
    self.confirmActive = NO;
    self.detailActive = NO;
    self.sliderStepLevel = 0;
    NSInteger count = (NSInteger)_catalog.size();
    self.selectedTab = (self.selectedTab + delta + count) % count;
    self.selectedRow = 0;
    [self rebuildSubTabs];
    [self reloadCatalogAndRows:NO];
    sohRevealRow(self.leftTable, 0);
}

- (void)switchSubTab:(NSInteger)delta {
    if (![self hasSubTabs] || !delta) return;
    self.confirmActive = NO;
    self.detailActive = NO;
    self.sliderStepLevel = 0;
    NSInteger count = (NSInteger)_catalog[self.selectedTab].subTabs.size();
    _selectedSubTabs[self.selectedTab] = ([self currentSubTabIndex] + delta + count) % count;
    self.selectedRow = 0;
    [self styleTabs];
    [self reloadCatalogAndRows:NO];
    sohRevealRow(self.leftTable, 0);
}

- (void)handleInput:(SOHSettingsInput)action {
    if (self.captureActive) {
        if (action == SOHSettingsInput::Back) {
            [self finishCaptureWithReload:YES];
        }
        return;
    }

    if (action == SOHSettingsInput::Toggle) {
        g_close_requested.store(true, std::memory_order_release);
        return;
    }

    if (self.confirmActive) {
        if (action == SOHSettingsInput::Up || action == SOHSettingsInput::Down) {
            self.confirmRow = (self.confirmRow == 0) ? 1 : 0;
            [self.leftTable reloadData];
        } else if (action == SOHSettingsInput::Back) {
            self.confirmActive = NO;
            self.confirmAction = nil;
            [self.leftTable reloadData];
            [self updateDetailPane];
        } else if (action == SOHSettingsInput::Confirm) {
            BOOL ok = (self.confirmRow == 1);
            void (^act)(void) = self.confirmAction;
            self.confirmActive = NO;
            self.confirmAction = nil;
            if (ok && act) act();
            [self reloadCatalogAndRows:YES];
        }
        return;
    }

    if (action == SOHSettingsInput::PreviousTab) {
        [self switchTab:-1];
        return;
    }
    if (action == SOHSettingsInput::NextTab) {
        [self switchTab:1];
        return;
    }
    if (action == SOHSettingsInput::PreviousSubTab || action == SOHSettingsInput::NextSubTab) {
        if ([self hasSubTabs]) {
            [self switchSubTab:(action == SOHSettingsInput::PreviousSubTab) ? -1 : 1];
            return;
        }
        // Page scroll fallback when tab has 1 sub-tab
        NSInteger step = (action == SOHSettingsInput::PreviousSubTab) ? -6 : 6;
        if (self.detailActive) {
            NSInteger count = [self tableView:self.choiceTable numberOfRowsInSection:0];
            if (count > 0) {
                self.detailRow = std::clamp<NSInteger>(self.detailRow + step, 0, count - 1);
                [self.choiceTable reloadData];
                sohRevealRow(self.choiceTable, self.detailRow);
            }
        } else if (!_rows.empty()) {
            self.selectedRow = std::clamp<NSInteger>(self.selectedRow + step, 0, (NSInteger)_rows.size() - 1);
            [self.leftTable reloadData];
            sohRevealRow(self.leftTable, self.selectedRow);
            [self updateDetailPane];
        }
        return;
    }

    // Right-pane active input
    if (self.detailActive) {
        const RowItem* r = [self currentRowItem];
        if (!r || r->disabled) {
            self.detailActive = NO;
            [self.leftTable reloadData];
            [self updateDetailPane];
            return;
        }
        if (action == SOHSettingsInput::Back) {
            self.detailActive = NO;
            [self.leftTable reloadData];
            [self updateDetailPane];
            return;
        }
        NSInteger count = [self tableView:self.choiceTable numberOfRowsInSection:0];
        if (action == SOHSettingsInput::Up || action == SOHSettingsInput::Down) {
            if (count > 0) {
                self.detailRow = std::clamp<NSInteger>(self.detailRow + (action == SOHSettingsInput::Up ? -1 : 1), 0, count - 1);
                [self.choiceTable reloadData];
                sohRevealRow(self.choiceTable, self.detailRow);
            }
            return;
        }
        if (r->kind == RowKind::ComboChoice) {
            if (action == SOHSettingsInput::Left) {
                self.detailActive = NO;
                [self.leftTable reloadData];
                [self updateDetailPane];
            } else if (action == SOHSettingsInput::Confirm) {
                int chosen = (int)self.detailRow;
                auto fn = r->onChoose;
                self.detailActive = NO;
                if (fn) fn(chosen);
                [self reloadCatalogAndRows:YES];
            }
            return;
        }
        if (r->kind == RowKind::ActionList) {
            if (action == SOHSettingsInput::Left) {
                self.detailActive = NO;
                [self.leftTable reloadData];
                [self updateDetailPane];
            } else if (action == SOHSettingsInput::Confirm) {
                if (self.detailRow >= 0 && self.detailRow < (NSInteger)r->actionOptions.size()) {
                    const auto opt = r->actionOptions[self.detailRow];
                    if (opt.requiresConfirm) {
                        self.detailActive = NO;
                        auto fn = opt.onSelect;
                        [self beginConfirmWithTitle:@(opt.confirmTitle.c_str())
                                               body:@(opt.confirmBody.c_str())
                                             button:@(opt.confirmButton.c_str())
                                             action:^{ if (fn) fn(); }];
                    } else {
                        if (!opt.keepDetailOpen) {
                            self.detailActive = NO;
                        }
                        if (opt.onSelect) opt.onSelect();
                        if (!self.captureActive && !g_close_requested.load(std::memory_order_relaxed)) {
                            [self reloadCatalogAndRows:YES];
                        }
                    }
                }
            }
            return;
        }
        if (r->kind == RowKind::IntSlider || r->kind == RowKind::FloatSlider) {
            if (action == SOHSettingsInput::Left || action == SOHSettingsInput::Right) {
                int dir = (action == SOHSettingsInput::Right) ? 1 : -1;
                if (self.detailRow == 0) {
                    [self nudgeSlider:*r direction:dir];
                } else if (self.detailRow == 1) {
                    self.sliderStepLevel = std::clamp<NSInteger>(self.sliderStepLevel + dir, 0, 2);
                    [self.choiceTable reloadData];
                } else if (action == SOHSettingsInput::Left) {
                    self.detailActive = NO;
                    [self.leftTable reloadData];
                    [self updateDetailPane];
                }
            } else if (action == SOHSettingsInput::Confirm) {
                if (self.detailRow == 1) {
                    self.sliderStepLevel = (self.sliderStepLevel + 1) % 3;
                    [self.choiceTable reloadData];
                } else if (self.detailRow == 2) {
                    if (r->kind == RowKind::IntSlider && r->onSetInt) r->onSetInt(r->intDefault);
                    else if (r->kind == RowKind::FloatSlider && r->onSetFloat) r->onSetFloat(r->floatDefault);
                    [self reloadCatalogAndRows:YES];
                } else {
                    self.detailActive = NO;
                    [self.leftTable reloadData];
                    [self updateDetailPane];
                }
            }
            return;
        }
    }

    // Left-pane navigation
    switch (action) {
        case SOHSettingsInput::Up:
        case SOHSettingsInput::Down: {
            if (_rows.empty()) return;
            NSInteger next = std::clamp<NSInteger>(self.selectedRow + (action == SOHSettingsInput::Up ? -1 : 1),
                                                   0, (NSInteger)_rows.size() - 1);
            if (next != self.selectedRow) {
                self.selectedRow = next;
                self.sliderStepLevel = 0;
                const RowItem* r = [self currentRowItem];
                self.detailRow = (r && r->kind == RowKind::ComboChoice) ? r->selectedChoiceIndex : 0;
                [self.leftTable reloadData];
                sohRevealRow(self.leftTable, next);
                [self updateDetailPane];
            } else {
                sohRevealRow(self.leftTable, next);
            }
        } break;

        case SOHSettingsInput::Left:
        case SOHSettingsInput::Right: {
            const RowItem* r = [self currentRowItem];
            if (!r || r->disabled) return;
            int dir = (action == SOHSettingsInput::Right) ? 1 : -1;
            if (r->kind == RowKind::BoolToggle || r->kind == RowKind::WindowToggle) {
                bool target = (dir > 0);
                if (r->boolValue != target && r->onToggle) {
                    r->onToggle(target);
                    [self reloadCatalogAndRows:YES];
                }
            } else if (r->kind == RowKind::IntSlider || r->kind == RowKind::FloatSlider) {
                [self nudgeSlider:*r direction:dir];
            } else if ((r->kind == RowKind::ComboChoice || r->kind == RowKind::ActionList) && dir > 0) {
                self.detailActive = YES;
                self.detailRow = (r->kind == RowKind::ComboChoice) ? r->selectedChoiceIndex : 0;
                [self.leftTable reloadData];
                [self updateDetailPane];
                sohRevealRow(self.choiceTable, self.detailRow);
            }
        } break;

        case SOHSettingsInput::Confirm: {
            const RowItem* r = [self currentRowItem];
            if (!r || r->disabled) return;
            if (r->kind == RowKind::BoolToggle || r->kind == RowKind::WindowToggle) {
                if (r->onToggle) {
                    r->onToggle(!r->boolValue);
                    [self reloadCatalogAndRows:YES];
                }
            } else if (r->kind == RowKind::ComboChoice || r->kind == RowKind::ActionList ||
                       r->kind == RowKind::IntSlider || r->kind == RowKind::FloatSlider) {
                self.detailActive = YES;
                self.detailRow = (r->kind == RowKind::ComboChoice) ? r->selectedChoiceIndex : 0;
                [self.leftTable reloadData];
                [self updateDetailPane];
                sohRevealRow(self.choiceTable, self.detailRow);
            } else if (r->kind == RowKind::Action) {
                if (r->requiresConfirm) {
                    [self beginConfirmForRow:*r];
                } else if (r->onAction) {
                    r->onAction();
                    if (!self.captureActive && !g_close_requested.load(std::memory_order_relaxed)) {
                        [self reloadCatalogAndRows:YES];
                    }
                }
            }
        } break;

        case SOHSettingsInput::Back:
            g_close_requested.store(true, std::memory_order_release);
            break;

        default:
            break;
    }
}

// MARK: - Hold Repeat & GameController / Siri Remote Polling

- (void)setHeldDirection:(int)dir {
    if (dir == self.heldDir) return;
    self.heldDir = dir;
    [self.repeatTimer invalidate];
    self.repeatTimer = nil;
    if (dir == 0) return;
    self.repeatAfter = CACurrentMediaTime() + 0.32;
    __weak SOHTVSettingsHost* weakSelf = self;
    self.repeatTimer = [NSTimer scheduledTimerWithTimeInterval:0.08 repeats:YES block:^(NSTimer* t) {
        SOHTVSettingsHost* s = weakSelf;
        if (!s || !g_open.load(std::memory_order_relaxed) || s.heldDir == 0) {
            [t invalidate];
            return;
        }
        if (CACurrentMediaTime() < s.repeatAfter) return;
        const SOHSettingsInput map[] = {
            SOHSettingsInput::Up, SOHSettingsInput::Up, SOHSettingsInput::Down,
            SOHSettingsInput::Left, SOHSettingsInput::Right
        };
        [s handleInput:map[s.heldDir]];
    }];
}

- (void)pollControllers {
    if (!g_open.load(std::memory_order_relaxed)) return;

    if (self.captureActive) {
        SDL_PumpEvents();
        const double now = CACurrentMediaTime();
        if (now >= self.captureDeadline) {
            [self finishCaptureWithReload:YES];
            return;
        }
        if (self.captureWaitingRelease) {
            bool anyHeld = false;
            for (GCController* c in GCController.controllers) {
                if (GCExtendedGamepad* g = c.extendedGamepad) {
                    if (g.buttonA.pressed || g.buttonB.pressed || g.buttonX.pressed || g.buttonY.pressed ||
                        g.leftShoulder.pressed || g.rightShoulder.pressed ||
                        g.leftTrigger.value > 0.35f || g.rightTrigger.value > 0.35f ||
                        g.dpad.up.pressed || g.dpad.down.pressed || g.dpad.left.pressed || g.dpad.right.pressed ||
                        g.buttonMenu.pressed || g.buttonOptions.pressed ||
                        std::fabs(g.leftThumbstick.xAxis.value) > 0.45f || std::fabs(g.leftThumbstick.yAxis.value) > 0.45f ||
                        std::fabs(g.rightThumbstick.xAxis.value) > 0.45f || std::fabs(g.rightThumbstick.yAxis.value) > 0.45f) {
                        anyHeld = true;
                        break;
                    }
                }
            }
            if (!anyHeld && now >= self.captureReadyAt) {
                self.captureWaitingRelease = NO;
                self.captureDeadline = now + 6.0;
                self.captureLastShownSec = 6;
                [self updateDetailPane];
            }
            return;
        }

        if (_capturePollFn && _capturePollFn()) {
            [self finishCaptureWithReload:YES];
            return;
        }
        int rem = std::max(1, (int)std::ceil(self.captureDeadline - now));
        if (rem != self.captureLastShownSec) {
            self.captureLastShownSec = rem;
            [self updateDetailPane];
        }
        return;
    }

    int buttons = 0;
    int stickDir = 0;
    bool zl = false, zr = false;

    for (GCController* c in GCController.controllers) {
        if (GCExtendedGamepad* g = c.extendedGamepad) {
            if (g.dpad.up.pressed) buttons |= 1;
            if (g.dpad.down.pressed) buttons |= 2;
            if (g.dpad.left.pressed) buttons |= 4;
            if (g.dpad.right.pressed) buttons |= 8;
            if (g.buttonA.pressed) buttons |= 16;
            if (g.buttonB.pressed) buttons |= 32;
            if (g.leftShoulder.pressed) buttons |= 64;
            if (g.rightShoulder.pressed) buttons |= 128;
            if (g.leftTrigger.value > 0.55f) zl = true;
            if (g.rightTrigger.value > 0.55f) zr = true;

            float sx = g.leftThumbstick.xAxis.value;
            float sy = g.leftThumbstick.yAxis.value;
            if (std::fabs(sy) >= std::fabs(sx)) {
                if (sy > 0.55f) stickDir = 1;       // Up
                else if (sy < -0.55f) stickDir = 2; // Down
            } else {
                if (sx < -0.55f) stickDir = 3;      // Left
                else if (sx > 0.55f) stickDir = 4;  // Right
            }
        }
    }

    const int edges = buttons & ~_lastButtons;
    const int prevDpad = _lastButtons & 0x0F;
    const int curDpad = buttons & 0x0F;
    _lastButtons = buttons;

    if (edges & 64) [self handleInput:SOHSettingsInput::PreviousTab];
    else if (edges & 128) [self handleInput:SOHSettingsInput::NextTab];
    else if (zl && !_lastZL) [self handleInput:SOHSettingsInput::PreviousSubTab];
    else if (zr && !_lastZR) [self handleInput:SOHSettingsInput::NextSubTab];
    else if (edges & 16) [self handleInput:SOHSettingsInput::Confirm];
    else if (edges & 32) [self handleInput:SOHSettingsInput::Back];
    else if (edges & 1) { [self handleInput:SOHSettingsInput::Up]; [self setHeldDirection:1]; }
    else if (edges & 2) { [self handleInput:SOHSettingsInput::Down]; [self setHeldDirection:2]; }
    else if (edges & 4) { [self handleInput:SOHSettingsInput::Left]; [self setHeldDirection:3]; }
    else if (edges & 8) { [self handleInput:SOHSettingsInput::Right]; [self setHeldDirection:4]; }

    _lastZL = zl;
    _lastZR = zr;

    if (prevDpad != 0 && curDpad == 0 && stickDir == 0) {
        [self setHeldDirection:0];
    }

    if (stickDir != _lastStickDir) {
        _lastStickDir = stickDir;
        if (stickDir == 1) [self handleInput:SOHSettingsInput::Up];
        else if (stickDir == 2) [self handleInput:SOHSettingsInput::Down];
        else if (stickDir == 3) [self handleInput:SOHSettingsInput::Left];
        else if (stickDir == 4) [self handleInput:SOHSettingsInput::Right];
        if (curDpad == 0) [self setHeldDirection:stickDir];
    }
}

- (void)startPolling {
    _lastButtons = 0;
    _lastStickDir = 0;
    _lastZL = false;
    _lastZR = false;
    // Snapshot currently held buttons so the opening press doesn't re-trigger immediately
    for (GCController* c in GCController.controllers) {
        if (GCExtendedGamepad* g = c.extendedGamepad) {
            if (g.buttonA.pressed) _lastButtons |= 16;
            if (g.buttonB.pressed) _lastButtons |= 32;
            if (g.leftShoulder.pressed) _lastButtons |= 64;
            if (g.rightShoulder.pressed) _lastButtons |= 128;
        }
    }
    if (!self.inputLink) {
        self.inputLink = [CADisplayLink displayLinkWithTarget:self selector:@selector(pollControllers)];
        [self.inputLink addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
    }
    if (!self.liveRefreshTimer) {
        __weak SOHTVSettingsHost* weakSelf = self;
        self.liveRefreshTimer = [NSTimer scheduledTimerWithTimeInterval:0.75 repeats:YES block:^(NSTimer* t) {
            (void)t;
            SOHTVSettingsHost* s = weakSelf;
            if (!s || !g_open.load(std::memory_order_relaxed)) return;
            // Keep live statuses (File Transfer URL, iCloud status) fresh while viewing Saves & Transfer
            if (s.confirmActive || s.selectedTab < 0 || s.selectedTab >= (NSInteger)s->_catalog.size()) return;
            const auto& subs = s->_catalog[s.selectedTab].subTabs;
            NSInteger sub = [s currentSubTabIndex];
            if (!subs.empty() && subs[sub].liveRefresh) {
                [s reloadCatalogAndRows:YES];
            }
        }];
    }
}

- (void)stopPolling {
    [self setHeldDirection:0];
    [self.inputLink invalidate];
    self.inputLink = nil;
    [self.liveRefreshTimer invalidate];
    self.liveRefreshTimer = nil;
}

// Siri Remote & hardware button support + Menu swallow so Apple TV never kicks to Home Screen
- (void)pressesBegan:(NSSet<UIPress*>*)presses withEvent:(UIPressesEvent*)event {
    BOOL handled = NO;
    for (UIPress* p in presses) {
        switch (p.type) {
            case UIPressTypeUpArrow:
                [self handleInput:SOHSettingsInput::Up];
                [self setHeldDirection:1];
                handled = YES;
                break;
            case UIPressTypeDownArrow:
                [self handleInput:SOHSettingsInput::Down];
                [self setHeldDirection:2];
                handled = YES;
                break;
            case UIPressTypeLeftArrow:
                [self handleInput:SOHSettingsInput::Left];
                [self setHeldDirection:3];
                handled = YES;
                break;
            case UIPressTypeRightArrow:
                [self handleInput:SOHSettingsInput::Right];
                [self setHeldDirection:4];
                handled = YES;
                break;
            case UIPressTypeSelect:
                [self handleInput:SOHSettingsInput::Confirm];
                handled = YES;
                break;
            case UIPressTypePlayPause:
                [self handleInput:SOHSettingsInput::NextTab];
                handled = YES;
                break;
            case UIPressTypeMenu:
                [self handleInput:SOHSettingsInput::Back];
                handled = YES;
                break;
            default:
                break;
        }
    }
    if (!handled) [super pressesBegan:presses withEvent:event];
}

- (void)pressesEnded:(NSSet<UIPress*>*)presses withEvent:(UIPressesEvent*)event {
    BOOL handled = NO;
    for (UIPress* p in presses) {
        if (p.type == UIPressTypeUpArrow || p.type == UIPressTypeDownArrow ||
            p.type == UIPressTypeLeftArrow || p.type == UIPressTypeRightArrow) {
            [self setHeldDirection:0];
            handled = YES;
        } else if (p.type == UIPressTypeMenu || p.type == UIPressTypeSelect || p.type == UIPressTypePlayPause) {
            handled = YES;
        }
    }
    if (!handled) [super pressesEnded:presses withEvent:event];
}

- (void)pressesChanged:(NSSet<UIPress*>*)presses withEvent:(UIPressesEvent*)event {
    for (UIPress* p in presses) if (p.type == UIPressTypeMenu) return;
    [super pressesChanged:presses withEvent:event];
}

- (void)pressesCancelled:(NSSet<UIPress*>*)presses withEvent:(UIPressesEvent*)event {
    [self setHeldDirection:0];
    for (UIPress* p in presses) if (p.type == UIPressTypeMenu) return;
    [super pressesCancelled:presses withEvent:event];
}

@end

// MARK: - Window Presentation & C++ Bridge

static void presentOnMainThread() {
    if (!g_settings_window) {
        UIWindowScene* scene = nil;
        for (UIScene* s in UIApplication.sharedApplication.connectedScenes) {
            if ([s isKindOfClass:UIWindowScene.class]) {
                scene = (UIWindowScene*)s;
                break;
            }
        }
        g_settings_window = scene ? [[UIWindow alloc] initWithWindowScene:scene]
                                  : [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
        g_settings_window.windowLevel = UIWindowLevelNormal + 5;
        g_settings_window.backgroundColor = UIColor.clearColor;
    }
    if (!g_prev_key_window) {
        for (UIScene* s in UIApplication.sharedApplication.connectedScenes) {
            if (![s isKindOfClass:UIWindowScene.class]) continue;
            for (UIWindow* w in ((UIWindowScene*)s).windows) {
                if (w != g_settings_window && w.isKeyWindow) {
                    g_prev_key_window = w;
                    break;
                }
            }
        }
    }
    if (!g_host_vc) {
        g_host_vc = [SOHTVSettingsHost new];
        g_settings_window.rootViewController = g_host_vc;
    } else {
        [g_host_vc rebuildTopTabs];
        [g_host_vc reloadCatalogAndRows:YES];
    }
    __weak SOHTVSettingsHost* weakHost = g_host_vc;
    g_begin_capture = [weakHost](const std::string& label, std::function<bool()> pollFn) {
        SOHTVSettingsHost* h = weakHost;
        if (!h) return;
        [h beginCaptureForTitle:@(label.c_str()) pollFn:std::move(pollFn)];
    };
    g_settings_window.hidden = NO;
    [g_settings_window makeKeyAndVisible];
    [g_host_vc startPolling];
}

static void dismissOnMainThread() {
    g_capturing_input.store(false, std::memory_order_release);
    if (g_host_vc) {
        if (g_host_vc.captureActive) {
            [g_host_vc finishCaptureWithReload:NO];
        }
        [g_host_vc stopPolling];
        g_host_vc.confirmActive = NO;
    }
    if (g_settings_window) {
        g_settings_window.hidden = YES;
    }
    if (g_prev_key_window) {
        [g_prev_key_window makeKeyAndVisible];
    }
}

void SOHTVOSSettings_SetMenu(Ship::Menu* menu) {
    g_soh_menu = menu;
}

void SOHTVOSSettings_SetOpen(bool open) {
    const bool prev = g_open.exchange(open, std::memory_order_acq_rel);
    if (prev == open) return;
    if (NSThread.isMainThread) {
        if (open) presentOnMainThread();
        else dismissOnMainThread();
    } else {
        dispatch_async(dispatch_get_main_queue(), ^{
            if (open) presentOnMainThread();
            else dismissOnMainThread();
        });
    }
}

bool SOHTVOSSettings_IsOpen(void) {
    return g_open.load(std::memory_order_relaxed);
}

bool SOHTVOSSettings_IsCapturingInput(void) {
    return g_capturing_input.load(std::memory_order_relaxed);
}

bool SOHTVOSSettings_ShouldUseClassicMenu(void) {
    return CVarGetInteger(CVAR_SETTING("TVOS.ClassicMenu"), 0) != 0;
}

void SOHTVOSSettings_SetClassicMenu(bool classic) {
    CVarSetInteger(CVAR_SETTING("TVOS.ClassicMenu"), classic ? 1 : 0);
    CVarSave();
}

bool SOHTVOSSettings_ConsumeCloseRequest(void) {
    return g_close_requested.exchange(false, std::memory_order_acq_rel);
}

bool SOHTVOSSettings_ConsumeClassicMenuRequest(void) {
    return g_classic_requested.exchange(false, std::memory_order_acq_rel);
}

// MARK: - Native 10-Foot Apple TV Error / Modal Dialog (replaces tiny ImGui modals on tvOS)

static std::atomic<int> g_modal_decision{ 0 };
static std::atomic<bool> g_modal_open{ false };

@interface SOHTVModalHost : GCEventViewController {
    int _lastButtons;
    int _lastStickDir;
}
@property(nonatomic, strong) UIView* card;
@property(nonatomic, strong) UIImageView* iconView;
@property(nonatomic, strong) UILabel* titleLabel;
@property(nonatomic, strong) UIView* divider;
@property(nonatomic, strong) UITextView* messageView;
@property(nonatomic, strong) UIStackView* buttonStack;
@property(nonatomic, strong) UIButton* btn1;
@property(nonatomic, strong) UIButton* btn2;
@property(nonatomic, strong) UILabel* footerLabel;
@property(nonatomic) NSInteger selectedButton; // 0 = btn1, 1 = btn2
@property(nonatomic) BOOL hasSecondButton;
@property(nonatomic, strong) CADisplayLink* pollLink;
- (void)configureTitle:(NSString*)title message:(NSString*)message button1:(NSString*)b1 button2:(NSString*)b2;
- (void)startPolling;
- (void)stopPolling;
@end

static UIWindow* g_modal_window = nil;
static UIWindow* g_modal_prev_key_window = nil;
static SOHTVModalHost* g_modal_vc = nil;

@implementation SOHTVModalHost

- (void)loadView {
    self.controllerUserInteractionEnabled = NO;
    self.view = [SOHSettingsView new];
    self.view.backgroundColor = [UIColor colorWithWhite:0 alpha:0.74];

    self.card = [SOHMenuBackdrop new];
    self.card.layer.cornerRadius = 22;
    self.card.clipsToBounds = YES;
    self.card.layer.borderWidth = 2.5;
    self.card.layer.borderColor = [tvTrim() colorWithAlphaComponent:0.80].CGColor;
    [self.view addSubview:self.card];

    self.iconView = [UIImageView new];
    self.iconView.contentMode = UIViewContentModeScaleAspectFit;
    UIImageSymbolConfiguration* cfg = [UIImageSymbolConfiguration configurationWithPointSize:54 weight:UIImageSymbolWeightSemibold];
    self.iconView.image = [UIImage systemImageNamed:@"exclamationmark.triangle.fill" withConfiguration:cfg];
    self.iconView.tintColor = tvTrim();
    [self.card addSubview:self.iconView];

    self.titleLabel = [UILabel new];
    self.titleLabel.font = [UIFont systemFontOfSize:40 weight:UIFontWeightBold];
    self.titleLabel.textColor = tvPaper();
    self.titleLabel.numberOfLines = 2;
    self.titleLabel.adjustsFontSizeToFitWidth = YES;
    self.titleLabel.minimumScaleFactor = 0.72;
    [self.card addSubview:self.titleLabel];

    self.divider = [UIView new];
    self.divider.backgroundColor = [tvTrim() colorWithAlphaComponent:0.35];
    [self.card addSubview:self.divider];

    self.messageView = [UITextView new];
    self.messageView.backgroundColor = UIColor.clearColor;
    self.messageView.selectable = NO;
    self.messageView.userInteractionEnabled = NO;
    self.messageView.font = [UIFont systemFontOfSize:29 weight:UIFontWeightRegular];
    self.messageView.textColor = [tvPaper() colorWithAlphaComponent:0.95];
    self.messageView.textContainerInset = UIEdgeInsetsMake(8, 0, 8, 0);
    [self.card addSubview:self.messageView];

    self.buttonStack = [UIStackView new];
    self.buttonStack.axis = UILayoutConstraintAxisHorizontal;
    self.buttonStack.distribution = UIStackViewDistributionFillEqually;
    self.buttonStack.spacing = 24;
    [self.card addSubview:self.buttonStack];

    self.btn1 = [SOHTabButton buttonWithType:UIButtonTypeCustom];
    self.btn1.titleLabel.font = [UIFont systemFontOfSize:28 weight:UIFontWeightSemibold];
    self.btn1.layer.cornerRadius = 12;
    [self.buttonStack addArrangedSubview:self.btn1];

    self.btn2 = [SOHTabButton buttonWithType:UIButtonTypeCustom];
    self.btn2.titleLabel.font = [UIFont systemFontOfSize:28 weight:UIFontWeightSemibold];
    self.btn2.layer.cornerRadius = 12;
    [self.buttonStack addArrangedSubview:self.btn2];

    self.footerLabel = [UILabel new];
    self.footerLabel.font = [UIFont systemFontOfSize:20 weight:UIFontWeightMedium];
    self.footerLabel.textColor = [tvPaper() colorWithAlphaComponent:0.78];
    self.footerLabel.textAlignment = NSTextAlignmentCenter;
    [self.card addSubview:self.footerLabel];
}

- (void)viewDidAppear:(BOOL)animated {
    [super viewDidAppear:animated];
    [self.view becomeFirstResponder];
}

- (void)styleButtons {
    auto styleBtn = [&](UIButton* b, BOOL sel) {
        [b setTitleColor:sel ? tvTrim() : [tvPaper() colorWithAlphaComponent:0.85] forState:UIControlStateNormal];
        b.backgroundColor = sel ? [tvTrim() colorWithAlphaComponent:0.20] : [UIColor colorWithWhite:1 alpha:0.06];
        b.layer.borderWidth = sel ? 2.5 : 1.0;
        b.layer.borderColor = (sel ? tvTrim() : [tvPaper() colorWithAlphaComponent:0.25]).CGColor;
    };
    styleBtn(self.btn1, self.selectedButton == 0);
    styleBtn(self.btn2, self.hasSecondButton && self.selectedButton == 1);
}

- (void)configureTitle:(NSString*)title message:(NSString*)message button1:(NSString*)b1 button2:(NSString*)b2 {
    [self loadViewIfNeeded];
    self.titleLabel.text = title.length ? title : @"Notice";
    self.messageView.text = message ?: @"";
    [self.btn1 setTitle:(b1.length ? b1 : @"OK") forState:UIControlStateNormal];
    self.hasSecondButton = (b2.length > 0);
    self.btn2.hidden = !self.hasSecondButton;
    if (self.hasSecondButton) {
        [self.btn2 setTitle:b2 forState:UIControlStateNormal];
    }
    self.selectedButton = 0;
    self.footerLabel.text = self.hasSecondButton
        ? @"← / →: choose button     A / Select: confirm     B / Menu: dismiss"
        : @"A / Select / B / Menu: dismiss";
    [self styleButtons];
    [self.view setNeedsLayout];
}

- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    CGSize sz = self.view.bounds.size;
    CGFloat cw = std::min<CGFloat>(1380, sz.width * 0.78);
    CGFloat ch = std::min<CGFloat>(740, sz.height * 0.74);
    self.card.frame = CGRectMake((sz.width - cw) / 2.0, (sz.height - ch) / 2.0, cw, ch);

    self.iconView.frame = CGRectMake(44, 34, 68, 68);
    self.titleLabel.frame = CGRectMake(132, 32, cw - 176, 72);
    self.divider.frame = CGRectMake(44, 122, cw - 88, 1.5);

    CGFloat btnY = ch - 148;
    self.messageView.frame = CGRectMake(48, 142, cw - 96, btnY - 160);
    CGFloat stackW = self.hasSecondButton ? std::min<CGFloat>(760, cw - 96) : 380;
    self.buttonStack.frame = CGRectMake((cw - stackW) / 2.0, btnY, stackW, 74);
    self.footerLabel.frame = CGRectMake(44, ch - 56, cw - 88, 36);
}

- (void)chooseMove:(int)delta {
    if (!self.hasSecondButton) return;
    self.selectedButton = (delta > 0) ? 1 : 0;
    [self styleButtons];
}

- (void)confirmCurrent {
    int result = (self.hasSecondButton && self.selectedButton == 1) ? 2 : 1;
    g_modal_decision.store(result, std::memory_order_release);
}

- (void)dismissBack {
    if (!self.hasSecondButton) {
        g_modal_decision.store(1, std::memory_order_release);
        return;
    }
    NSString* b2Title = [self.btn2 titleForState:UIControlStateNormal] ?: @"";
    const BOOL destructiveSecond =
        ([b2Title caseInsensitiveCompare:@"Exit"] == NSOrderedSame) ||
        ([b2Title caseInsensitiveCompare:@"Quit"] == NSOrderedSame);
    if (destructiveSecond && self.selectedButton == 0) {
        // Require a second press (or explicit confirm) before exiting the app on accidental Menu/B.
        self.selectedButton = 1;
        [self styleButtons];
        return;
    }
    g_modal_decision.store(2, std::memory_order_release);
}

- (void)pollModalControllers {
    if (!g_modal_open.load(std::memory_order_relaxed)) return;
    int buttons = 0;
    int stickDir = 0;
    for (GCController* c in GCController.controllers) {
        if (GCExtendedGamepad* g = c.extendedGamepad) {
            if (g.dpad.left.pressed || g.dpad.up.pressed) buttons |= 1;
            if (g.dpad.right.pressed || g.dpad.down.pressed) buttons |= 2;
            if (g.buttonA.pressed) buttons |= 4;
            if (g.buttonB.pressed) buttons |= 8;
            float sx = g.leftThumbstick.xAxis.value;
            if (sx < -0.55f) stickDir = -1;
            else if (sx > 0.55f) stickDir = 1;
        }
    }
    int edges = buttons & ~_lastButtons;
    _lastButtons = buttons;
    if (edges & 1) [self chooseMove:-1];
    else if (edges & 2) [self chooseMove:1];
    else if (edges & 4) [self confirmCurrent];
    else if (edges & 8) [self dismissBack];

    if (stickDir != _lastStickDir) {
        _lastStickDir = stickDir;
        if (stickDir != 0) [self chooseMove:stickDir];
    }
}

- (void)startPolling {
    _lastButtons = 0;
    _lastStickDir = 0;
    for (GCController* c in GCController.controllers) {
        if (GCExtendedGamepad* g = c.extendedGamepad) {
            if (g.dpad.left.pressed || g.dpad.up.pressed) _lastButtons |= 1;
            if (g.dpad.right.pressed || g.dpad.down.pressed) _lastButtons |= 2;
            if (g.buttonA.pressed) _lastButtons |= 4;
            if (g.buttonB.pressed) _lastButtons |= 8;
            float sx = g.leftThumbstick.xAxis.value;
            if (sx < -0.55f) _lastStickDir = -1;
            else if (sx > 0.55f) _lastStickDir = 1;
        }
    }
    if (!self.pollLink) {
        self.pollLink = [CADisplayLink displayLinkWithTarget:self selector:@selector(pollModalControllers)];
        [self.pollLink addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
    }
}

- (void)stopPolling {
    [self.pollLink invalidate];
    self.pollLink = nil;
}

- (void)pressesBegan:(NSSet<UIPress*>*)presses withEvent:(UIPressesEvent*)event {
    BOOL handled = NO;
    for (UIPress* p in presses) {
        switch (p.type) {
            case UIPressTypeLeftArrow:
            case UIPressTypeUpArrow:
                [self chooseMove:-1];
                handled = YES;
                break;
            case UIPressTypeRightArrow:
            case UIPressTypeDownArrow:
                [self chooseMove:1];
                handled = YES;
                break;
            case UIPressTypeSelect:
                [self confirmCurrent];
                handled = YES;
                break;
            case UIPressTypeMenu:
                [self dismissBack];
                handled = YES;
                break;
            default:
                break;
        }
    }
    if (!handled) [super pressesBegan:presses withEvent:event];
}

- (void)pressesEnded:(NSSet<UIPress*>*)presses withEvent:(UIPressesEvent*)event {
    for (UIPress* p in presses) {
        if (p.type == UIPressTypeMenu || p.type == UIPressTypeSelect ||
            p.type == UIPressTypeLeftArrow || p.type == UIPressTypeRightArrow ||
            p.type == UIPressTypeUpArrow || p.type == UIPressTypeDownArrow) return;
    }
    [super pressesEnded:presses withEvent:event];
}

- (void)pressesChanged:(NSSet<UIPress*>*)presses withEvent:(UIPressesEvent*)event {
    for (UIPress* p in presses) if (p.type == UIPressTypeMenu) return;
    [super pressesChanged:presses withEvent:event];
}

- (void)pressesCancelled:(NSSet<UIPress*>*)presses withEvent:(UIPressesEvent*)event {
    for (UIPress* p in presses) if (p.type == UIPressTypeMenu) return;
    [super pressesCancelled:presses withEvent:event];
}

@end

static void presentModalOnMain(NSString* title, NSString* message, NSString* b1, NSString* b2) {
    if (!g_modal_window) {
        UIWindowScene* scene = nil;
        for (UIScene* s in UIApplication.sharedApplication.connectedScenes) {
            if ([s isKindOfClass:UIWindowScene.class]) { scene = (UIWindowScene*)s; break; }
        }
        g_modal_window = scene ? [[UIWindow alloc] initWithWindowScene:scene]
                               : [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
        g_modal_window.windowLevel = UIWindowLevelNormal + 10;
        g_modal_window.backgroundColor = UIColor.clearColor;
    }
    if (!g_modal_prev_key_window) {
        for (UIScene* s in UIApplication.sharedApplication.connectedScenes) {
            if (![s isKindOfClass:UIWindowScene.class]) continue;
            for (UIWindow* w in ((UIWindowScene*)s).windows) {
                if (w != g_modal_window && w.isKeyWindow) { g_modal_prev_key_window = w; break; }
            }
        }
    }
    if (!g_modal_vc) {
        g_modal_vc = [SOHTVModalHost new];
        g_modal_window.rootViewController = g_modal_vc;
    }
    [g_modal_vc configureTitle:title message:message button1:b1 button2:b2];
    g_modal_window.hidden = NO;
    [g_modal_window makeKeyAndVisible];
    [g_modal_vc startPolling];
}

static void dismissModalOnMain() {
    if (g_modal_vc) [g_modal_vc stopPolling];
    if (g_modal_window) g_modal_window.hidden = YES;
    if (g_modal_prev_key_window) {
        [g_modal_prev_key_window makeKeyAndVisible];
        g_modal_prev_key_window = nil;
    }
}

void SOHTVOSModal_Show(const char* title, const char* message, const char* button1, const char* button2) {
    g_modal_decision.store(0, std::memory_order_release);
    g_modal_open.store(true, std::memory_order_release);
    NSString* nsTitle = @(title ? title : "");
    NSString* nsMsg = @(message ? message : "");
    NSString* nsB1 = @(button1 ? button1 : "OK");
    NSString* nsB2 = @(button2 ? button2 : "");
    if (NSThread.isMainThread) {
        presentModalOnMain(nsTitle, nsMsg, nsB1, nsB2);
    } else {
        dispatch_async(dispatch_get_main_queue(), ^{
            presentModalOnMain(nsTitle, nsMsg, nsB1, nsB2);
        });
    }
}

void SOHTVOSModal_Hide(void) {
    if (!g_modal_open.exchange(false, std::memory_order_acq_rel)) return;
    g_modal_decision.store(0, std::memory_order_release);
    if (NSThread.isMainThread) {
        dismissModalOnMain();
    } else {
        dispatch_async(dispatch_get_main_queue(), ^{
            dismissModalOnMain();
        });
    }
}

int SOHTVOSModal_PollDecision(void) {
    return g_modal_decision.exchange(0, std::memory_order_acq_rel);
}

bool SOHTVOSModal_IsOpen(void) {
    return g_modal_open.load(std::memory_order_relaxed);
}

void SOHTVOSSettings_SyncInputBlock(void) {
    static constexpr int32_t kTvosOverlayInputBlockId = 0x54564F53; // 'TVOS'
    static bool sBlocked = false;
    static double sReleaseUntil = 0.0;

    auto ctx = Ship::Context::GetRawInstance();
    auto wnd = ctx ? ctx->GetWindow() : nullptr;
    auto gui = wnd ? wnd->GetGui() : nullptr;
    const bool classicMenuOpen = gui && gui->GetMenuOrMenubarVisible();
    const bool overlayOpen = g_open.load(std::memory_order_relaxed) ||
                             g_modal_open.load(std::memory_order_relaxed) ||
                             classicMenuOpen;
    const double now = CACurrentMediaTime();
    if (overlayOpen) {
        sReleaseUntil = now + 0.18;
    }

    bool anyFaceHeld = false;
    if (!overlayOpen && sBlocked) {
        for (GCController* c in GCController.controllers) {
            if (GCExtendedGamepad* g = c.extendedGamepad) {
                if (g.buttonA.pressed || g.buttonB.pressed || g.buttonX.pressed || g.buttonY.pressed ||
                    g.buttonOptions.pressed) {
                    anyFaceHeld = true;
                    break;
                }
            }
        }
    }

    const bool shouldBlock = overlayOpen || (sBlocked && (anyFaceHeld || now < sReleaseUntil));
    if (shouldBlock != sBlocked) {
        sBlocked = shouldBlock;
        auto deck = ctx ? ctx->GetControlDeck() : nullptr;
        if (deck) {
            if (shouldBlock) {
                deck->BlockGameInput(kTvosOverlayInputBlockId);
            } else {
                deck->UnblockGameInput(kTvosOverlayInputBlockId);
            }
        }
    }
}

#endif // __TVOS__
