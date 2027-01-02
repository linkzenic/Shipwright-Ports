#pragma once

#include "Menu.h"
#include "soh/ShipInit.hpp"
#include "soh/cvar_prefixes.h"
#include <ship/Context.h>
#include <ship/window/Window.h>
#include <ship/window/gui/Gui.h>
#include <cmath>
#include <cstring>
#include <set>

namespace SohTV {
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

static bool hasIntFormatSpecifier(const char* fmt) {
    if (!fmt) return false;
    for (const char* p = fmt; *p; ++p) {
        if (*p != '%') continue;
        ++p;
        if (*p == '%') continue;
        while (*p && std::strchr("-+ #0123456789.*", *p)) ++p;
        while (*p == 'h' || *p == 'l' || *p == 'z' || *p == 'j' || *p == 't') ++p;
        if (*p && std::strchr("diuoxX", *p)) return true;
    }
    return false;
}

static std::string formatSliderInt(int32_t value, const UIWidgets::IntSliderOptions& opts, const std::string& rawName) {
    char buf[96] = {};
    if (opts.format && opts.format[0]) {
        if (hasIntFormatSpecifier(opts.format)) {
            std::snprintf(buf, sizeof(buf), opts.format, value);
            return std::string(buf);
        }
        return std::string(opts.format);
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
#if defined(__ANDROID__) || (defined(__IOS__) && !defined(__TVOS__))
    WidgetInfo* widget = nullptr; // Live registry; valid for this frame only.
    bool embedded = false;
#endif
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
    bool isModified = false;
    uint8_t sourceBucket = 0;

    // Combo choices
    std::vector<int32_t> choiceKeys;
    std::vector<std::string> choiceLabels;
    int selectedChoiceIndex = 0;
    bool dropdown = false;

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
#if defined(__ANDROID__) || (defined(__IOS__) && !defined(__TVOS__))
            if (w.options && w.preFunc) w.ResetDisables();
#else
            w.ResetDisables();
#endif
            if (w.preFunc != nullptr) {
                w.preFunc(w);
            }
            if (w.isHidden) continue;

            if (w.type == WIDGET_SEPARATOR_TEXT) {
                currentGroup = cleanWidgetLabel(w.name);
                continue;
            }
            // Keep Classic's sidebar and saved indices intact. The mobile and TV
            // menus expose the same widgets as two mutually exclusive pages.
            if (headerName == "Enhancements" && sidebarName == "Quality of Life" &&
                (currentGroup == "Movement Profile" || currentGroup == "Quick Select") !=
                    (defaultGroup == "Remake Mode")) continue;
#if defined(__ANDROID__) || (defined(__IOS__) && !defined(__TVOS__))
            if (w.type == WIDGET_SEPARATOR || w.type == WIDGET_SEARCH) continue;
#else
            if (w.type == WIDGET_SEPARATOR || w.type == WIDGET_SEARCH || w.type == WIDGET_CUSTOM ||
                w.type == WIDGET_INPUT || w.type == WIDGET_CVAR_INPUT || w.type == WIDGET_CVAR_COLOR_PICKER ||
                w.type == WIDGET_COLOR_PICKER) {
                continue;
            }

#endif
            if (!onlyGroups.empty() && onlyGroups.count(currentGroup) == 0) {
                continue;
            }

            if (sidebarName == "Cheats" && currentGroup == "Save States") {
                // Classic has two checkboxes and two text widgets. Keep the acknowledgement
                // as an explicit confirmation, not a separate preference or an orphan row.
                if (w.name != "I promise I have read the warning") continue;
                RowItem state;
                state.key = "cheats/save-states";
                state.group = "SAVE STATES";
                state.title = "Enable Save States";
                state.symbol = "exclamationmark.triangle";
                state.kind = RowKind::BoolToggle;
                state.boolValue = CVarGetInteger(CVAR_CHEAT("SaveStatesEnabled"), 0);
                state.disabled = raceLock;
                if (raceLock) state.disabledReason = "Disabled by Race Lockout.";
                state.tooltip = "Warning: Save states do not save game progress. They break when you change areas "
                                "or cross loading zones, even through doors. Use normal in-game saves. "
                                "Problems caused by save states are unsupported.";
                state.onToggle = [](bool enabled) {
                    if (CVarGetInteger(CVAR_SETTING("DisableChanges"), 0)) return;
                    CVarSetInteger(CVAR_CHEAT("SaveStatePromise"), enabled);
                    CVarSetInteger(CVAR_CHEAT("SaveStatesEnabled"), enabled);
                    saveCVars();
                };
                state.requiresConfirm = !state.boolValue;
                state.confirmTitle = "Enable Save States?";
                state.confirmBody = state.tooltip;
                state.confirmButton = "I Understand, Enable";
                state.onAction = [set = state.onToggle] { set(true); };
                out.push_back(std::move(state));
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
            item.dropdown = currentGroup == "Quick Select" && w.type == WIDGET_CVAR_COMBOBOX;
            if (currentGroup == "Quick Select" && label == "Reset Remake Options") item.group = "Profile";
            std::transform(item.group.begin(), item.group.end(), item.group.begin(), ::toupper);
            item.title = label;
            item.tooltip = (w.options && !w.options->tooltip.empty()) ? w.options->tooltip : "";
            item.disabled = isDisabled;
            item.disabledReason = disabledReason;

            WidgetInfo* wPtr = &w;

#if defined(__ANDROID__) || (defined(__IOS__) && !defined(__TVOS__))
            item.widget = &w;
            if (w.type == WIDGET_CUSTOM || w.type == WIDGET_WINDOW_BUTTON || w.type == WIDGET_CVAR_BTN_SELECTOR ||
                w.type == WIDGET_INPUT || w.type == WIDGET_CVAR_INPUT || w.type == WIDGET_CVAR_COLOR_PICKER ||
                w.type == WIDGET_COLOR_PICKER) {
                item.embedded = true;
                item.symbol = symbolForRow(item.group, item.title, item.kind);
                out.push_back(std::move(item));
                continue;
            }
#endif
            switch (w.type) {
                case WIDGET_CVAR_CHECKBOX: {
                    if (!w.cVar) continue;
                    auto opts = std::static_pointer_cast<UIWidgets::CheckboxOptions>(w.options);
                    bool cur = CVarGetInteger(w.cVar, opts->defaultValue ? 1 : 0) != 0;
                    item.kind = RowKind::BoolToggle;
                    item.boolValue = cur;
                    item.isModified = (cur != opts->defaultValue);
                    item.subtitle = cur ? "On" : "Off";
                    item.onToggle = [wPtr](bool val) {
                        CVarSetInteger(wPtr->cVar, val ? 1 : 0);
#ifdef __TVOS__
                        // MobileTouchMenu already dispatches this after toggling a checkbox.
                        ShipInit::Init(wPtr->cVar);
#endif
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
                    item.isModified = (cur != static_cast<int32_t>(opts->defaultIndex));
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
                    item.isModified = (cur != opts->defaultValue);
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
                    item.isModified = (std::fabs(cur - opts->defaultValue) > 1e-4f);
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

} // namespace SohTV
