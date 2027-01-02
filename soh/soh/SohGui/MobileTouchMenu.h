#pragma once

#if defined(__ANDROID__) || (defined(__IOS__) && !defined(__TVOS__))
#include "Menu.h"
#include "MobileMenuPages.h"
#include "MobileShortcuts.h"
#include "ResolutionEditor.h"
#include "SettingsSlider.h"
#include "TVControllerRows.h"
#include "MobileSettingsRows.h"
#include "soh/Enhancements/mod_menu.h"
#include "soh/ShipInit.hpp"
#include <ship/window/gui/IconsFontAwesome4.h>
#include "MobileDialog.h"
#include "SohModals.h"
#include "soh/OTRGlobals.h"
#include <ship/window/gui/ConsoleWindow.h>
#include <string_view>

namespace SohGui {
extern std::shared_ptr<SohModalWindow> mModalWindow;
}

namespace Ship {
// Keep the Apple TV organization, but resolve pages against the live mobile
// registry so platform controls and newly registered pages remain accessible.
class MobileTouchMenu : private MobileMenuPages {
    static constexpr const char* names[] = {
        "SYSTEM", "VIDEO", "AUDIO", "INPUT", "GAMEPLAY", "MODES", "CHEATS", "EDITOR", "RANDO"
    };
    using Row = SohTV::RowItem;
    using Kind = SohTV::RowKind;
    std::string lastPage, key;
    bool searching = false;
    bool focusSearch = false;
    char searchQuery[96]{};
    std::string detailKey;
    std::string countPage;
    size_t rowCount = 0;
    static constexpr ImU32 paper = IM_COL32(220,235,255,255);
    static constexpr ImU32 muted = IM_COL32(186,207,239,255);
    static constexpr ImU32 white = IM_COL32_WHITE;
    static constexpr const char* icons[] = { ICON_FA_COG, ICON_FA_DESKTOP, ICON_FA_VOLUME_UP,
        ICON_FA_GAMEPAD, ICON_FA_STAR, ICON_FA_FIRE, ICON_FA_MAGIC, ICON_FA_PENCIL, ICON_FA_RANDOM };

  public:
    static bool classicOnly(const std::string& name) {
        static const std::set<std::string> skip = {
            "Menu Controller Navigation", "Cursor Always Visible",
            "Search In Sidebar", "Allow background inputs", "Toggle Fullscreen", "Windowed Fullscreen",
            "Popout Bindings Window"
        };
        return skip.contains(name);
    }
  private:
    std::function<bool()> capture;
    double armed = 0, deadline = 0;
    std::string captureTitle;
    int previousFrame = -1;
    bool inDetail = false, enterDetail = false;

    static bool pressed(ImGuiKey pad, ImGuiKey stick) {
        return ImGui::IsKeyPressed(pad) || ImGui::IsKeyPressed(stick);
    }

    static bool ready() {
        return !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) && !ImGui::IsAnyItemActive();
    }

    static void scrollList() {
        // A drag in the list gutter or over empty space must not steal a slider or scrollbar drag.
        auto* window = ImGui::GetCurrentWindow();
        const ImGuiID active = ImGui::GetActiveID();
        if ((active == 0 || active == window->MoveId || active == window->RootWindow->MoveId) &&
            ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
            ImGui::IsMouseDragging(0) && ImGui::GetScrollMaxY() > 0) {
            ImGui::SetScrollY(ImGui::GetScrollY() - ImGui::GetIO().MouseDelta.y);
        }
    }

    static void label(const std::string& text, ImVec2 pos, float width, float size, ImU32 color, bool center = false) {
        auto font = ImGui::GetFont();
        float length = font->CalcTextSizeA(size, FLT_MAX, 0, text.c_str()).x;
        if (length > width && length > 0) size *= width / length;
        if (center) pos.x += (width - std::min(width, length)) * .5f;
        pos.y -= size * .5f;
        ImGui::GetWindowDrawList()->AddText(font, size, pos, color, text.c_str());
    }

    static bool cell(const char* id, ImVec2 size, bool selected, bool subtle = false, bool nav = false,
                     bool isTab = false) {
        ImGui::PushID(id);
        auto p = ImGui::GetCursorScreenPos();
        bool pressed = ImGui::InvisibleButton("##cell", size, nav ? ImGuiButtonFlags_EnableNav : ImGuiButtonFlags_None);
        const bool swipedY = ImGui::GetScrollMaxY() > 0 && std::abs(ImGui::GetMouseDragDelta().y) > ImGui::GetFontSize()*.35f;
        const bool swipedX = ImGui::GetScrollMaxX() > 0 && std::abs(ImGui::GetMouseDragDelta().x) > ImGui::GetFontSize()*.35f;
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0) && (swipedY || swipedX)) {
            ImGui::ClearActiveID();
            pressed = false;
        }
        bool focus = nav && ImGui::IsItemFocused() && ImGui::GetIO().NavVisible;
        // SDL retains the last fingertip position after release. It is not a hovering pointer.
        const bool hovered = ImGui::IsItemHovered() &&
                             (!isTab || ImGui::GetIO().MouseSource != ImGuiMouseSource_TouchScreen ||
                              ImGui::IsMouseDown(ImGuiMouseButton_Left));
        auto dl = ImGui::GetWindowDrawList();
        float rounding = ImGui::GetFontSize() * .25f;
        ImVec2 end(p.x + size.x, p.y + size.y);
        dl->AddRectFilled(p, end, IM_COL32(255,255,255, selected ? 39 : hovered ? 24 : subtle ? 0 : 8), rounding);
        if (selected || focus) dl->AddRect(p, end, white, rounding, 0, focus ? 3 : 1.6f);
        ImGui::PopID();
        return pressed;
    }

    static void closeMenu(Menu& menu) {
        menu.ToggleVisibility();
        if (!Ship::Context::GetRawInstance()->GetWindow()->GetGui()->GetMenuOrMenubarVisible()) {
            ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
        }
    }

    static int countCsvItems(const char* cvar) {
        const char* raw = CVarGetString(cvar, "");
        if (!raw || !raw[0]) return 0;
        int count = 0;
        bool inItem = false;
        for (const char* p = raw; *p; ++p) {
            if (*p == ',') {
                if (inItem) ++count;
                inItem = false;
            } else if (*p != ' ' && *p != '\t') {
                inItem = true;
            }
        }
        return inItem ? count + 1 : count;
    }

    void leaveDetail() {
        draftKey.clear();
        inDetail = enterDetail = false;
        ImGui::NavMoveRequestCancel();
        if (ImGui::IsAnyItemActive()) ImGui::ClearActiveID();
        ImGui::SetWindowFocus();
    }

    void navigation(float u, unsigned shortcuts) {
        auto& group = pages[tab];
        auto& index = selected[tab];
        if (shortcuts) {
            leaveDetail();
            if (shortcuts & MobileShortcuts::PreviousPage) index = (index + group.size()-1) % group.size();
            if (shortcuts & MobileShortcuts::NextPage) index = (index + 1) % group.size();
            if (shortcuts & MobileShortcuts::PreviousTab) advance(-1);
            if (shortcuts & MobileShortcuts::NextTab) advance(1);
        }
        for (int level : {0,1}) {
            int count = level ? static_cast<int>(pages[tab].size()) : Count;
            if (count < 2) continue;
            const float avail = ImGui::GetContentRegionAvail().x;
            // Fixed rows: shrink gaps and labels, never put tabs in a scrolling child.
            const auto [gap, w] = fitTabs(avail, ImGui::GetStyle().ItemSpacing.x, count);
            const float inset = std::min(u * .2f, w * .05f);
            const float h = u * (level ? 1.88f : 2.1f);
            ImGui::PushID(level);
            for (int i = 0; i < count; ++i) {
                if (i) ImGui::SameLine(0, gap);
                auto p = ImGui::GetCursorScreenPos();
                bool active = level ? selected[tab] == static_cast<size_t>(i) : tab == i;
                std::string title = level ? pages[tab][i].title : names[i];
                if (cell(title.c_str(), {w,h}, active, !level, false, true)) {
                    if (level) selected[tab] = i;
                    else if (!pages[i].empty()) tab = i;
                }
                if (level && w > u*7) {
                    const char* symbol = icons[tab];
                    if (title == "Mods") symbol = ICON_FA_PUZZLE_PIECE;
                    if (title == "Network") symbol = ICON_FA_GLOBE;
                    if (title == "Dev Tools") symbol = ICON_FA_WRENCH;
                    if (title == "HUD & Alerts") symbol = ICON_FA_BELL;
                    if (title == "Touch Controls") symbol = ICON_FA_HAND_POINTER_O;
                    if (title == "Dual Screen") symbol = ICON_FA_CLONE;
                    if (title == "Time & States") symbol = ICON_FA_CLOCK_O;
                    if (title == "Visuals") symbol = ICON_FA_MAGIC;
                    if (title == "Controller HUD") symbol = ICON_FA_DESKTOP;
                    if (title == "Play & Seed") symbol = ICON_FA_PLAY;
                    if (title == "World & Logic") symbol = ICON_FA_GLOBE;
                    if (title == "Shuffles & Hints") symbol = ICON_FA_RANDOM;
                    if (title == "Pools & Filters") symbol = ICON_FA_LIST;
                    if (title == "Trackers & Tools") symbol = ICON_FA_WRENCH;
                    title = std::string(symbol) + "  " + title;
                }
                label(title, {p.x + inset,p.y+h*.5f}, w-2*inset, u*.83f, active ? white : muted, true);
            }
            ImGui::PopID();
        }
    }

    static const char* icon(const Row& r) {
        if (r.symbol == "gamecontroller") return ICON_FA_GAMEPAD;
        if (r.symbol == "tv" || r.symbol == "macwindow") return ICON_FA_DESKTOP;
        if (r.symbol == "paintpalette") return ICON_FA_PAINT_BRUSH;
        if (r.symbol == "speaker.wave.2") return ICON_FA_VOLUME_UP;
        if (r.symbol == "network") return ICON_FA_GLOBE;
        if (r.symbol == "shuffle") return ICON_FA_RANDOM;
        if (r.symbol == "arrow.counterclockwise") return ICON_FA_UNDO;
        if (r.symbol == "puzzlepiece.extension") return ICON_FA_PUZZLE_PIECE;
        if (r.kind == Kind::BoolToggle) return ICON_FA_POWER_OFF;
        if (r.kind == Kind::Action) return ICON_FA_BOLT;
        if (r.kind == Kind::Info && !r.embedded) return ICON_FA_INFO_CIRCLE;
        return ICON_FA_SLIDERS;
    }

    std::vector<Row> buildRandoToolRows(Menu& menu) {
        std::vector<Row> rows;
        auto& entries = menu.GetMenuEntries();
        auto rIt = entries.find("Randomizer");
        if (rIt == entries.end()) return rows;
        auto gui = Ship::Context::GetRawInstance()->GetWindow()->GetGui();

        for (const auto& tool : randoToolPages) {
            auto sIt = rIt->second.sidebars.find(tool.section);
            if (sIt == rIt->second.sidebars.end()) continue;
            if (tool.section == "Plandomizer") {
                WidgetInfo* editorWidget = nullptr;
                for (auto& col : sIt->second.columnWidgets) {
                    for (auto& w : col) {
                        if (w.type == WIDGET_WINDOW_BUTTON) {
                            editorWidget = &w;
                            break;
                        }
                    }
                    if (editorWidget) break;
                }
                auto win = (gui && editorWidget && editorWidget->windowName)
                    ? gui->GetGuiWindow(editorWidget->windowName) : nullptr;
                Row row;
                row.key = "rando/tools/plandomizer";
                row.group = "TOOLS";
                row.title = "Plandomizer";
                row.kind = Kind::Info;
                row.symbol = "shuffle";
                row.subtitle = (win && win->IsVisible()) ? "Window open" : "Select to open editor";
                row.tooltip = "Customize exact item placements with the Plandomizer editor.";
                row.widget = editorWidget;
                row.embedded = editorWidget != nullptr;
                rows.push_back(std::move(row));
                continue;
            }

            WidgetInfo* toggleWidget = nullptr;
            WidgetInfo* settingsWidget = nullptr;
            for (auto& col : sIt->second.columnWidgets) {
                for (auto& w : col) {
                    if (w.type != WIDGET_WINDOW_BUTTON || !w.windowName) continue;
                    std::string_view wname(w.windowName);
                    if (wname.find("Settings") != std::string_view::npos) settingsWidget = &w;
                    else toggleWidget = &w;
                }
            }
            std::string winName = (toggleWidget && toggleWidget->windowName) ? toggleWidget->windowName : tool.section;
            auto overlayWin = gui ? gui->GetGuiWindow(winName) : nullptr;
            Row row;
            row.key = "rando/tracker/" + tool.section;
            row.group = "TRACKERS";
            row.title = tool.section;
            row.kind = Kind::BoolToggle;
            row.boolValue = overlayWin && overlayWin->IsVisible();
            row.symbol = "shuffle";
            row.subtitle = row.boolValue ? "Shown" : "Hidden";
            row.tooltip = "Toggle the " + tool.section + " overlay. Select this row to adjust its settings below.";
            row.widget = settingsWidget;
            row.embedded = settingsWidget != nullptr;
            row.onToggle = [winName](bool on) {
                auto g = Ship::Context::GetRawInstance()->GetWindow()->GetGui();
                if (auto target = g ? g->GetGuiWindow(winName) : nullptr) {
                    if (on) target->Show();
                    else target->Hide();
                }
            };
            rows.push_back(std::move(row));
        }
        return rows;
    }

    std::vector<Row> buildRows(Menu& menu, const Page& page) {
        if (page.section == "Mod Menu") return SohTV::buildInstalledModsRows(false);
        if (page.header == "Editor") return SohTV::editorTabs().at(selected[Editor]).builder(&menu);
        if (page.title == "Bindings") return SohTV::buildControllerBindingsRows();
        if (page.title == "Sticks & Gyro") return SohTV::buildSticksAndGyroRows();
        if (page.header == "Randomizer" && page.section == "Trackers & Tools") return buildRandoToolRows(menu);

        std::vector<Row> rows;
        if (page.header == "Randomizer" && page.section == "World & Logic") {
            SohTV::appendSidebarWidgets(rows, &menu, "Randomizer", "Logic/Access", "Logic & Access");
            for (auto& r : rows) r.sourceBucket = 1;
            const size_t split = rows.size();
            SohTV::appendSidebarWidgets(rows, &menu, "Randomizer", "Dungeons", "Dungeons");
            for (size_t i = split; i < rows.size(); ++i) rows[i].sourceBucket = 2;
        } else if (page.header == "Randomizer" && page.section == "Shuffles & Hints") {
            SohTV::appendSidebarWidgets(rows, &menu, "Randomizer", "Shuffles", "Shuffles");
            for (auto& r : rows) r.sourceBucket = 1;
            const size_t split = rows.size();
            SohTV::appendSidebarWidgets(rows, &menu, "Randomizer", "Hints/Traps", "Hints & Traps");
            for (size_t i = split; i < rows.size(); ++i) rows[i].sourceBucket = 2;
        } else {
            std::set<std::string> groups;
            if (page.title == "Resources") groups = {"Infinite...", "Items"};
            if (page.title == "World & Glitches") groups = {"Misc", "Glitch Aids", "Despawn Timers", "Speed Modifier"};
            if (page.title == "Time & States") groups = {"Time of Day", "Instant Age Change", "Save States", "Beta Quest"};
            SohTV::appendSidebarWidgets(rows, &menu, page.header, page.section, page.title, groups);
            if (page.header == "Settings" && page.section == "Graphics") {
                const bool advanced = CVarGetInteger(CVAR_PREFIX_ADVANCED_RESOLUTION ".Enabled", 0);
                // These Classic labels already appear beside the controls in the detail pane.
                std::erase_if(rows, [advanced](const Row& r) {
                    if (r.title.starts_with("Viewport dimensions:") || r.title.starts_with("Internal resolution:") ||
                        r.title == "Force aspect ratio" || r.title == "(Select \"Off\" to disable.)") return true;
                    if (r.title == "AspectRatioCustom") return !advanced || !SohGui::ShowCustomAspectRatioFields();
                    return !advanced && (r.title == "Aspect Ratio" || r.title == "MoreResolutionSettings");
                });
                for (auto& r : rows) {
                    if (r.disabled && r.title == "Internal Resolution" && advanced &&
                        CVarGetInteger(CVAR_PREFIX_ADVANCED_RESOLUTION ".VerticalResolutionToggle", 0)) {
                        r.disabledReason = "To use the slider, turn off fixed vertical resolution in Resolution & Scaling.";
                    } else if (r.title == "Enable advanced settings.") {
                        r.title = "Advanced Resolution";
                        r.tooltip = "Show aspect ratio, fixed resolution and integer scaling controls.";
                    } else if (r.title == "AspectRatioCustom") {
                        r.title = "Custom Aspect Ratio";
                    } else if (r.title == "MoreResolutionSettings") {
                        r.title = "Resolution & Scaling";
                    } else if (r.title == "Aspect Ratio") {
                        r.tooltip = "Choose Off to use the display's aspect ratio, or Custom to set your own.";
                    }
                }
            }
            if (page.header == "Settings" && page.section == "Notifications") {
                SohTV::appendSidebarWidgets(rows, &menu, "Enhancements", "Timers", "Timers");
                SohTV::appendSidebarWidgets(rows, &menu, "Enhancements", "Gameplay Stats", "Gameplay Stats");
                SohTV::appendSidebarWidgets(rows, &menu, "Enhancements", "Time Splits", "Time Splits");
            }
            if (page.header == "Settings" && page.section == "Touch Controls") {
                auto toggle = std::find_if(rows.begin(), rows.end(), [](const Row& row) {
                    return row.widget && row.widget->cVar &&
                           std::string_view(row.widget->cVar) == CVAR_SETTING("TouchControls.Disabled");
                });
                if (toggle != rows.end()) std::rotate(rows.begin(), toggle, toggle + 1);
            }
        }
        std::erase_if(rows, [](auto& r) { return classicOnly(r.title) || r.kind == Kind::WindowToggle; });
        if (page.header == "Randomizer" && page.section == "General") {
            for (auto& r : rows) {
                if (r.title == "Randomize All Settings") {
                    r.requiresConfirm = true;
                    r.confirmTitle = "Randomize All Settings?";
                    r.confirmBody = "Replace all current randomizer settings with random valid values (excluding tricks)?";
                    r.confirmButton = "Randomize";
                    r.subtitle = "Randomize all rules (confirms first)";
                } else if (r.title == "Generate Randomizer") {
                    r.subtitle = r.disabled ? "Open File Select to generate" : "Create a new randomized seed";
                } else if (r.title == "Seed") {
                    r.subtitle = "Edit, roll, or clear seed";
                    r.tooltip = "Enter an alphanumeric seed, roll a random value, or leave blank for a random seed.";
                } else if (r.title == "Spoiler File") {
                    r.kind = Kind::Info;
                    r.embedded = false;
                    r.widget = nullptr;
                    if (CVarGetInteger(CVAR_RANDOMIZER_SETTING("DontGenerateSpoiler"), 0)) {
                        r.subtitle = "Disabled";
                        r.tooltip = "Spoiler log generation is currently disabled in settings.";
                    } else {
                        const char* log = CVarGetString(CVAR_GENERAL("SpoilerLog"), "");
                        r.subtitle = (log && log[0]) ? log : "Not generated yet";
                        r.tooltip = (log && log[0]) ? std::string("Latest spoiler file:\n") + log
                                                    : "Generate a seed to produce a spoiler log.";
                    }
                }
            }
        }
        if (page.header == "Settings" && page.section == "General") {
            Row about;
            about.title = "About";
            about.group = "INFORMATION";
            about.key = "about";
            for (const auto& r : rows) {
                if (r.group == "ABOUT") about.tooltip += r.title + "\n";
            }
            std::erase_if(rows, [](const Row& r) { return r.group == "ABOUT"; });
            rows.push_back(std::move(about));
            std::string menuGroup = rows.empty() ? "" : rows.front().group;
            size_t insertAt = 0;
            while (insertAt < rows.size() && rows[insertAt].group == menuGroup) {
                rows[insertAt].group = "MENU";
                ++insertAt;
            }
            if (!rows.empty()) rows.front().symbol = "macwindow";
            for (const auto& action : {"Reset Game", "Quit SoH"}) {
                Row row;
                row.key = row.title = action;
                row.group = "GAME ACTIONS";
                row.kind = Kind::Action;
                const bool quit = row.title == "Quit SoH";
                row.symbol = quit ? "bolt.circle" : "arrow.counterclockwise";
                row.subtitle = quit ? "Close the game" : "Return to the title screen";
                row.tooltip = "Unsaved progress will be lost.";
                row.onAction = [quit]() {
                    SohGui::mModalWindow->RegisterPopup(quit ? "Quit SoH" : "Reset Game",
                        quit ? "Quit and lose unsaved progress?" : "Reset and lose unsaved progress?",
                        quit ? "Quit" : "Reset", "Cancel", [quit]() {
                            auto window = Ship::Context::GetRawInstance()->GetWindow();
                            if (quit) window->Close();
                            else std::reinterpret_pointer_cast<Ship::ConsoleWindow>(
                                window->GetGui()->GetGuiWindow("Console"))->Dispatch("reset");
                        }, nullptr);
                };
                rows.insert(rows.begin() + static_cast<std::ptrdiff_t>(insertAt++), std::move(row));
            }
        }
        for (auto& row : rows) {
            if (row.subtitle == "Press A to run") row.subtitle = "Select for options";
        }
        return rows;
    }

    static void pill(ImVec2 p, float u, bool on) {
        auto* dl = ImGui::GetWindowDrawList();
        float half = u*2.35f, h = u*1.25f;
        dl->AddRect(p, {p.x+half*2,p.y+h}, IM_COL32(220,235,255,90), u*.23f);
        float x = p.x + (on ? half : 0);
        dl->AddRectFilled({x+2,p.y+2}, {x+half-2,p.y+h-2},
                          on ? ImGui::GetColorU32(ImGuiCol_Button) : IM_COL32(220,235,255,48), u*.18f);
        label("OFF", {p.x,p.y+h/2}, half, u*.68f, on ? IM_COL32(220,235,255,120) : white, true);
        label("ON", {p.x+half,p.y+h/2}, half, u*.68f, on ? white : IM_COL32(220,235,255,120), true);
    }

    static void setSwitch(Row& row, bool value) {
        if (!row.onToggle || row.disabled || value == row.boolValue) return;
        if (value && row.requiresConfirm) {
            SohGui::mModalWindow->RegisterPopup(row.confirmTitle, row.confirmBody, "Cancel",
                                               row.confirmButton, nullptr, row.onAction);
            return;
        }
        row.onToggle(value);
        if (row.widget && row.widget->type == WIDGET_CVAR_CHECKBOX) ShipInit::Init(row.widget->cVar);
    }

    std::string draftKey;
    int draftValue = 0;

    void rowList(std::vector<Row>& rows, float u, Menu& menu) {
        bool moved = false;
        if (ready() && !rows.empty()) {
            const bool left = pressed(ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadLStickLeft);
            if (inDetail) {
                if (left) leaveDetail();
            } else {
                int index = std::find_if(rows.begin(), rows.end(), [&](auto& row){return row.key == key;}) - rows.begin();
                int step = int(pressed(ImGuiKey_GamepadDpadDown, ImGuiKey_GamepadLStickDown) ||
                               ImGui::IsKeyPressed(ImGuiKey_DownArrow)) -
                           int(pressed(ImGuiKey_GamepadDpadUp, ImGuiKey_GamepadLStickUp) ||
                               ImGui::IsKeyPressed(ImGuiKey_UpArrow));
                if (step) {
                    index = std::clamp(index + step, 0, int(rows.size()) - 1);
                    key = rows[index].key;
                    moved = true;
                    ImGui::NavMoveRequestCancel();
                }
                auto& row = rows[index];
                bool ok = ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) ||
                          ImGui::IsKeyPressed(ImGuiKey_Enter, false);
                bool right = pressed(ImGuiKey_GamepadDpadRight, ImGuiKey_GamepadLStickRight);
                if (!row.disabled && (right || ok || left)) {
                    if (row.kind == Kind::BoolToggle && row.onToggle) {
                        if (right && row.embedded) {
                            inDetail = enterDetail = true;
                        } else {
                            bool value = ok ? !row.boolValue : right;
                            setSwitch(row, value);
                        }
                    } else if (!left && (row.kind != Kind::Info || row.embedded)) {
                        inDetail = enterDetail = true;
                    }
                    ImGui::NavMoveRequestCancel();
                }
            }
        }
        std::string group;
        for (auto& r : rows) {
            if (r.group != group) {
                group = r.group;
                auto p = ImGui::GetCursorScreenPos();
                label(group, {p.x+u*.4f,p.y+.49f*u}, ImGui::GetContentRegionAvail().x, u*.72f, paper);
                ImGui::Dummy({0,u});
            }
            const bool toggle = r.kind == Kind::BoolToggle && !r.disabled;
            const float w = ImGui::GetContentRegionAvail().x;
            const float h = u*2.55f;
            auto p = ImGui::GetCursorScreenPos();
            const bool pressed = cell(r.key.c_str(), {w,h}, key == r.key);
            if (pressed) {
                key = r.key;
                inDetail = enterDetail = false;
            }
            if (moved && key == r.key) {
                auto* pane = ImGui::GetCurrentWindow();
                if (p.y < pane->InnerRect.Min.y || p.y+h > pane->InnerRect.Max.y) ImGui::SetScrollHereY(.5f);
            }
            const ImU32 color = r.disabled ? IM_COL32(220,235,255,130) : paper;
            label(icon(r), {p.x+u*.28f,p.y+h/2}, u*1.45f, u*1.08f, color, true);
            p.x += 2*u;
            std::string subtitle = r.disabled ? "Unavailable" : toggle ? "" : r.subtitle;
            label(r.title,{p.x,p.y+h*(subtitle.empty()?.5f:.32f)}, w-u*(toggle ? 7.6f : 2.5f), u*.97f, color);
            if (!subtitle.empty()) label(subtitle,{p.x,p.y+h*.75f}, w-2.6f*u,u*.7f,muted);
            const float pillX = p.x + w - 7.15f * u;
            if (toggle) pill({pillX, p.y+u*.65f}, u, r.boolValue);
            if (pressed && toggle) {
                if (!r.embedded || ImGui::GetIO().MousePos.x >= pillX - u * 0.4f) {
                    setSwitch(r, !r.boolValue);
                }
            }
        }
        scrollList();
    }

    void detail(Menu& menu, Row& r, float u) {
        auto p = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x;
        label(icon(r), {p.x,p.y+1.6f*u}, 3*u, 2.35f*u, white, true);
        label(r.title, {p.x+3.6f*u,p.y+1.6f*u}, width-3.7f*u, 1.39f*u, white);
        ImGui::Dummy({0,3.2f*u});
        const bool resolution = r.kind == Kind::FloatSlider && r.widget && r.widget->cVar &&
                                std::string_view(r.widget->cVar) == CVAR_INTERNAL_RESOLUTION;
        if (r.disabled || (!resolution && !r.dropdown && r.kind != Kind::BoolToggle && !r.subtitle.empty())) {
            ImGui::TextWrapped("%s", r.disabled ? "Unavailable" : r.subtitle.c_str());
        }
        if (resolution) SohGui::DrawResolutionDimensions();
        const auto description = [&]() {
            ImGui::PushStyleColor(ImGuiCol_Text, muted);
            ImGui::TextWrapped("%s", (r.disabled && !r.disabledReason.empty() ? r.disabledReason : r.tooltip).c_str());
            ImGui::PopStyleColor();
        };
        if (!resolution || r.disabled) description();
        if (draftKey != r.key) draftKey.clear();
        if (r.disabled) return;
        ImGui::Spacing();
        const bool activateTrack = enterDetail && (r.kind == Kind::IntSlider || r.kind == Kind::FloatSlider);
        if (enterDetail) {
            if (!activateTrack) ImGui::SetKeyboardFocusHere();
            ImGui::SetNavCursorVisible(true);
            enterDetail = false;
        }
        auto run = [&r](const auto& action, bool destructive, std::function<void()> callback) {
            if (!callback) return;
            if (action.requiresConfirm || destructive) {
                SohGui::mModalWindow->RegisterPopup(
                    action.requiresConfirm ? action.confirmTitle : r.group == "ENABLED MODS" ? "Disable Mod?" : "Remove Binding?",
                    action.requiresConfirm ? action.confirmBody : r.group == "ENABLED MODS" ? r.title : "Remove the selected controller binding?",
                    action.requiresConfirm ? action.confirmButton : r.group == "ENABLED MODS" ? "Disable" : "Remove", "Cancel", callback, nullptr);
            } else callback();
        };
        if (SohTV::saveNumber(r)) {
            int value = draftKey == r.key ? std::clamp(draftValue, r.intMin, r.intMax) : r.intValue;
            ImGui::SetNextItemWidth(width);
            if (UIWidgets::SettingsSlider("##saveAmount", &value, r.intMin, r.intMax, "%d", ImGuiSliderFlags_AlwaysClamp, activateTrack)) {
                draftKey = r.key;
                draftValue = value;
            }
            float half = (width - ImGui::GetStyle().ItemSpacing.x) * .5f;
            if (ImGui::Button("Apply", {half, 2*u})) {
                if (draftKey == r.key && value != r.intValue) r.onSetInt(value);
                draftKey.clear();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", {half, 2*u})) draftKey.clear();
        } else if (r.kind == Kind::ActionList) {
            int n = 0;
            for (auto& option : r.actionOptions) {
                ImGui::PushID(n++);
                auto pos = ImGui::GetCursorScreenPos();
                if (cell("action", {width, 2*u}, false, false, true)) run(option, option.destructive, option.onSelect);
                label(option.label, {pos.x+u*.55f,pos.y+u}, width-u, u*.92f, paper);
                ImGui::PopID();
            }
        } else if (!r.widget && r.kind == Kind::IntSlider && r.onSetInt) {
            int v = r.intValue;
            ImGui::SetNextItemWidth(width);
            if (UIWidgets::SettingsSlider("##amount", &v, r.intMin, r.intMax, "%d", ImGuiSliderFlags_AlwaysClamp, activateTrack))
                r.onSetInt(v);
            if (ImGui::Button("Reset to Default", {width,2*u})) r.onSetInt(r.intDefault);
        } else if (r.kind == Kind::ComboChoice && r.dropdown) {
            ImGui::PushID(r.key.c_str());
            ImGui::SetNextItemWidth(width);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {u*.6f, u*.45f});
            if (ImGui::BeginCombo("##choice", r.subtitle.c_str(), ImGuiComboFlags_HeightRegular)) {
                for (int i = 0; i < static_cast<int>(r.choiceLabels.size()); ++i) {
                    const bool selected = i == r.selectedChoiceIndex;
                    if (ImGui::Selectable(r.choiceLabels[i].c_str(), selected, 0, {0, u*1.8f})) {
                        r.onChoose(i);
                        if (r.widget) ShipInit::Init(r.widget->cVar);
                        leaveDetail();
                    }
                    if (selected) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            ImGui::PopStyleVar();
            ImGui::PopID();
        } else if (r.kind == Kind::ComboChoice) {
            for (int i = 0; i < static_cast<int>(r.choiceLabels.size()); ++i) {
                ImGui::PushID(i);
                auto pos = ImGui::GetCursorScreenPos();
                if (cell("choice", {width, 2*u}, i == r.selectedChoiceIndex, false, true)) {
                    r.onChoose(i);
                    if (r.widget && r.widget->type == WIDGET_CVAR_COMBOBOX) ShipInit::Init(r.widget->cVar);
                }
                label(r.choiceLabels[i], {pos.x+u*.55f,pos.y+u}, width-u, u*.92f, paper);
                ImGui::PopID();
            }
        } else if (r.kind == Kind::Action) {
            if (ImGui::Button(r.title.c_str(), {width,2*u})) run(r, false, r.onAction);
        } else if (r.widget && (r.embedded || r.kind == Kind::IntSlider || r.kind == Kind::FloatSlider)) {
            auto widget = *r.widget;
            widget.sameLine = false;
            widget.preFunc = nullptr;
            if (activateTrack && r.kind == Kind::IntSlider) {
                auto options = std::make_shared<UIWidgets::IntSliderOptions>(
                    *std::static_pointer_cast<UIWidgets::IntSliderOptions>(widget.options));
                options->activateTrack = true;
                widget.options = options;
            } else if (resolution || (activateTrack && r.kind == Kind::FloatSlider)) {
                auto options = std::make_shared<UIWidgets::FloatSliderOptions>(
                    *std::static_pointer_cast<UIWidgets::FloatSliderOptions>(widget.options));
                options->activateTrack = activateTrack;
                if (resolution) {
                    options->labelPosition = UIWidgets::LabelPositions::Within;
                    options->size = {std::min(width, std::max(12.0f * u, width * 0.78f)), 0.0f};
                    options->tooltip.clear();
                }
                widget.options = options;
            }
            menu.MenuDrawItem(widget, menu.GetMenuThemeColor());
            if (resolution) description();
        }
        scrollList();
    }

    static void drawOriginal(Menu& menu, const Page& page) {
        auto& updates = MenuInit::GetUpdateFuncs();
        if (updates.contains(page.header) && updates.at(page.header).contains(page.section))
            for (auto& update : updates.at(page.header).at(page.section)) update();
        auto& sidebar = menu.GetMenuEntries().at(page.header).sidebars.at(page.section);
        ImGui::PushID(page.header.c_str());
        ImGui::PushID(page.section.c_str());
        ImGui::PushTextWrapPos(0);
        int column = 0;
        for (auto& widgets : sidebar.columnWidgets) {
            ImGui::PushID(column++);
            for (auto& widget : widgets) {
                menu.MenuDrawItem(widget, menu.GetMenuThemeColor());
            }
            ImGui::PopID();
        }
        ImGui::PopTextWrapPos();
        ImGui::PopID();
        ImGui::PopID();
    }

    void content(Menu& menu, const Page& page, float u, float height) {
        const std::string id = page.header + "/" + page.section + "/" + page.title;
        if (id != lastPage) {
            key.clear();
            draftKey.clear();
            inDetail = enterDetail = false;
            if (page.section == "Mod Menu") ModMenu_Refresh();
            lastPage = id;
        }
        ImGui::PushID(id.c_str());
        const float w = ImGui::GetContentRegionAvail().x;
        bool editors = page.header == "Dev Tools" || page.header == "Network" ||
                       page.section == "Input Viewer" ||
                       page.section == "Cosmetics Editor" || page.section == "Audio Editor" ||
                       page.section == "Presets" || page.section == "Dual Screen";
        if (page.header == "Randomizer" && page.section == "Pools & Filters" && !randoPoolPages.empty()) {
            ImGui::SetNextWindowScroll({0, 0});
            ImGui::BeginChild("RandoPoolsPage", {0, height}, ImGuiChildFlags_NavFlattened,
                              ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            const int poolCount = static_cast<int>(randoPoolPages.size());
            const auto [gap, pillW] = fitTabs(ImGui::GetContentRegionAvail().x, ImGui::GetStyle().ItemSpacing.x, poolCount);
            const float pillH = u * 1.85f;
            for (int i = 0; i < poolCount; ++i) {
                if (i) ImGui::SameLine(0, gap);
                auto p = ImGui::GetCursorScreenPos();
                const auto& pool = randoPoolPages[i];
                std::string labelText = pool.title;
                int activeCount = 0;
                if (pool.section == "Check Locations") activeCount = countCsvItems(CVAR_RANDOMIZER_SETTING("ExcludedLocations"));
                else if (pool.section == "Tricks/Glitches") activeCount = countCsvItems(CVAR_RANDOMIZER_SETTING("EnabledTricks"));
                if (activeCount > 0) labelText += " (" + std::to_string(activeCount) + ")";
                if (cell(pool.section.c_str(), {pillW, pillH}, currentRandoPool == static_cast<size_t>(i), false, false, true)) {
                    currentRandoPool = static_cast<size_t>(i);
                }
                label(labelText, {p.x + u * .2f, p.y + pillH * .5f}, pillW - u * .4f, u * .80f,
                      currentRandoPool == static_cast<size_t>(i) ? white : muted, true);
            }
            ImGui::Spacing();
            ImGui::BeginChild("RandoPoolWidgets", {0, 0}, ImGuiChildFlags_NavFlattened);
            drawOriginal(menu, randoPoolPages[currentRandoPool]);
            scrollList();
            ImGui::EndChild();
            ImGui::EndChild();
        } else if (editors) {
            auto& entry = menu.GetMenuEntries().at(page.header);
            ImGui::BeginChild("Editor", {0,height}, ImGuiChildFlags_NavFlattened);
            std::string section = page.section;
            if (page.header == "Dev Tools" || page.header == "Network") {
                const auto& sections = entry.sidebarOrder;
                auto& selected = editorPage[page.header];
                if (!entry.sidebars.contains(selected)) selected = section;
                ImGui::SetNextItemWidth(-1);
                if (ImGui::BeginCombo("##tool", selected.c_str())) {
                    for (auto& name : sections) {
                        if (name == "Search" || name == "Save Editor") continue;
                        if (ImGui::Selectable(name.c_str(), selected == name)) selected = name;
                    }
                    ImGui::EndCombo();
                }
                section = selected;
            }
            auto& updates = MenuInit::GetUpdateFuncs();
            if (updates.contains(page.header) && updates.at(page.header).contains(section))
                for (auto& fn : updates.at(page.header).at(section)) fn();
            ImGui::PushTextWrapPos(0);
            int col = 0;
            for (auto& column : entry.sidebars.at(section).columnWidgets) {
                ImGui::PushID(col++);
                for (auto& widget : column) menu.MenuDrawItem(widget, menu.GetMenuThemeColor());
                ImGui::PopID();
            }
            ImGui::PopTextWrapPos();
            scrollList();
            ImGui::EndChild();
        } else {
            auto rows = buildRows(menu,page);
            for (auto& row : rows) SohTV::normalizeSwitch(row);
            const bool randoFilterable = page.header == "Randomizer" &&
                (page.section == "World & Logic" || page.section == "Shuffles & Hints");
            size_t modifiedCount = 0;
            if (randoFilterable) {
                for (const auto& r : rows) if (r.isModified) ++modifiedCount;
            }
            auto p = ImGui::GetCursorScreenPos();
            if (randoFilterable) ImGui::SetNextWindowScroll({0, 0});
            ImGui::BeginChild("Options", {w*.505f,height}, ImGuiChildFlags_NavFlattened,
                              randoFilterable ? ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse
                                              : ImGuiWindowFlags_None);
            if (randoFilterable) {
                auto& activeFilter = randoFilter[id];
                const char* firstLabel = page.section == "World & Logic" ? "Logic" : "Shuffles";
                const char* secondLabel = page.section == "World & Logic" ? "Dungeons" : "Hints";
                std::string modLabel = modifiedCount > 0 ? ("Modified (" + std::to_string(modifiedCount) + ")") : "Modified";
                const std::array<std::string, 4> labels = { "All", firstLabel, secondLabel, modLabel };
                const auto [gap, fw] = fitTabs(ImGui::GetContentRegionAvail().x, ImGui::GetStyle().ItemSpacing.x, 4);
                const float fh = u * 1.55f;
                for (int fi = 0; fi < 4; ++fi) {
                    if (fi) ImGui::SameLine(0, gap);
                    auto fp = ImGui::GetCursorScreenPos();
                    if (cell(("rf" + std::to_string(fi)).c_str(), {fw, fh}, activeFilter == fi, false, false, true)) {
                        activeFilter = fi;
                    }
                    label(labels[fi], {fp.x + u * .15f, fp.y + fh * .5f}, fw - u * .3f, u * .72f,
                          activeFilter == fi ? white : muted, true);
                }
                ImGui::Spacing();
                if (activeFilter == 1) std::erase_if(rows, [](const Row& r) { return r.sourceBucket != 1; });
                else if (activeFilter == 2) std::erase_if(rows, [](const Row& r) { return r.sourceBucket != 2; });
                else if (activeFilter == 3) std::erase_if(rows, [](const Row& r) { return !r.isModified; });
                ImGui::BeginChild("FilteredSettings", {0, 0}, ImGuiChildFlags_NavFlattened);
            }
            countPage = id;
            rowCount = rows.size();
            if (!rows.empty() && std::none_of(rows.begin(), rows.end(), [&](auto& r){return r.key == key;}))
                key = rows.front().key;
            if (rows.empty()) {
                ImGui::TextUnformatted(randoFilterable && randoFilter[id] == 3
                                           ? "All settings are at their defaults."
                                           : "No settings available.");
            }
            rowList(rows,u,menu);
            if (randoFilterable) ImGui::EndChild();
            ImGui::EndChild();
            auto dl = ImGui::GetWindowDrawList();
            dl->AddLine({p.x+w*.52f,p.y},{p.x+w*.52f,p.y+height},IM_COL32(255,255,255,75),1.5f);
            ImGui::SameLine(0,w*.035f);
            ImGui::BeginChild("Detail", {0,height}, ImGuiChildFlags_None,
                              inDetail ? ImGuiWindowFlags_None : ImGuiWindowFlags_NoNavInputs);
            if (enterDetail) ImGui::SetWindowFocus();
            if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(0)) inDetail = true;
            for (auto& row : rows) if (row.key == key) {
                if (detailKey != key) {
                    ImGui::SetScrollY(0);
                    detailKey = key;
                }
                ImGui::PushID(key.c_str());
                detail(menu,row,u);
                ImGui::PopID();
                break;
            }
            ImGui::EndChild();
        }
        ImGui::PopID();
    }

    void drawSearchPane(Menu& menu, float u, float height) {
        if (focusSearch) {
            ImGui::SetKeyboardFocusHere();
            focusSearch = false;
        }
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##mobileSearch", "Search settings", searchQuery, sizeof(searchQuery));
        ImGui::Spacing();
        const float w = ImGui::GetContentRegionAvail().x;
        const float paneHeight = std::max(2.0f * u, height - ImGui::GetFrameHeightWithSpacing() - u * 0.4f);

        std::vector<Row> matches;
        if (searchQuery[0] != '\0') {
            for (int t = 0; t < Count; ++t) {
                if (t == Editor) continue;
                for (const auto& p : pages[t]) {
                    const bool isClassicEditor =
                        p.header == "Dev Tools" || p.header == "Network" ||
                        p.section == "Input Viewer" || p.section == "Cosmetics Editor" ||
                        p.section == "Audio Editor" || p.section == "Presets" ||
                        (p.header == "Randomizer" && p.section == "Pools & Filters");
                    if (isClassicEditor) continue;
                    auto pageRows = buildRows(menu, p);
                    for (auto& r : pageRows) {
                        SohTV::normalizeSwitch(r);
                        if (ImStristr(r.title.c_str(), nullptr, searchQuery, nullptr) ||
                            ImStristr(r.group.c_str(), nullptr, searchQuery, nullptr) ||
                            ImStristr(p.title.c_str(), nullptr, searchQuery, nullptr)) {
                            r.key = "search/" + p.header + "/" + p.section + "/" + r.key;
                            r.group = std::string(names[t]) + "  /  " + p.title;
                            matches.push_back(std::move(r));
                        }
                    }
                }
            }
        }

        if (!matches.empty() && std::none_of(matches.begin(), matches.end(), [&](auto& r) { return r.key == key; }))
            key = matches.front().key;
        auto origin = ImGui::GetCursorScreenPos();
        ImGui::BeginChild("SearchOptions", {w * .505f, paneHeight}, ImGuiChildFlags_NavFlattened);
        if (searchQuery[0] == '\0') {
            ImGui::TextUnformatted("Type a setting name to search across all menus.");
        } else if (matches.empty()) {
            ImGui::TextUnformatted("No matching settings.");
        } else {
            rowList(matches, u, menu);
        }
        ImGui::EndChild();
        auto dl = ImGui::GetWindowDrawList();
        dl->AddLine({origin.x + w * .52f, origin.y}, {origin.x + w * .52f, origin.y + paneHeight},
                    IM_COL32(255, 255, 255, 75), 1.5f);
        ImGui::SameLine(0, w * .035f);
        ImGui::BeginChild("SearchDetail", {0, paneHeight}, ImGuiChildFlags_None,
                          inDetail ? ImGuiWindowFlags_None : ImGuiWindowFlags_NoNavInputs);
        if (enterDetail) ImGui::SetWindowFocus();
        if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(0)) inDetail = true;
        for (auto& row : matches) {
            if (row.key == key) {
                if (detailKey != key) {
                    ImGui::SetScrollY(0);
                    detailKey = key;
                }
                ImGui::PushID(key.c_str());
                detail(menu, row, u);
                ImGui::PopID();
                break;
            }
        }
        ImGui::EndChild();
    }

    std::map<std::string,std::string> editorPage;
    std::map<std::string,int> randoFilter;
  public:
    void draw(Menu& menu, WidgetInfo& search) {
        (void)search;
        auto& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
        if (previousFrame + 1 != ImGui::GetFrameCount()) {
            capture = nullptr;
            lastPage.clear();
            draftKey.clear();
            searchQuery[0] = '\0';
            inDetail = enterDetail = searching = focusSearch = false;
        }
        previousFrame = ImGui::GetFrameCount();
        SohTV::g_begin_capture = [this](const std::string& title, std::function<bool()> fn) {
            capture = std::move(fn);
            captureTitle = title;
            armed = ImGui::GetTime() + .35;
            deadline = armed + 12;
        };
        refresh(menu, SohTV::editorTabs());
        if (pages[tab].empty()) return;
        const auto* viewport = ImGui::GetMainViewport();
        SohGui::MobileDialog card(OTRGlobals::Instance->fontStandardLargest, true);
        const float unit = ImGui::GetFontSize();
        ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, {0.5f, 0.5f});
        ImGui::SetNextWindowSize({viewport->WorkSize.x * 0.9167f, viewport->WorkSize.y * 0.898f});
        ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0,0,0,0));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {unit * 0.28f, unit * 0.32f});
        ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, unit*.55f);
        ImGui::SetNextWindowScroll({0, 0});
        const bool visible = ImGui::Begin("SoH Settings##Mobile", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoScrollWithMouse);
        if (visible) {
            card.drawBackdrop();

            const bool allow = !capture && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) &&
                               !io.WantTextInput && !ImGui::IsMouseDown(0);
            const unsigned shortcuts = MobileShortcuts::read(allow);
            if (shortcuts & MobileShortcuts::Back) {
                if (searching) {
                    searching = false;
                } else if (inDetail) {
                    leaveDetail();
                } else {
                    closeMenu(menu);
                }
            }
            if (capture) {
                const double now = ImGui::GetTime();
                ImGui::Text("Binding: %s", captureTitle.c_str());
                ImGui::Text("Release controls, then press a button or move a stick.  %.0f s", deadline-now);
                bool held = false;
                for (int k = ImGuiKey_GamepadStart; k <= ImGuiKey_GamepadRStickDown; ++k)
                    held |= ImGui::IsKeyDown(static_cast<ImGuiKey>(k));
                if (now < armed && held) armed = now + .15;
                if (now >= deadline || ImGui::Button("Cancel") || (now >= armed && capture())) {
                    capture = nullptr;
                    inDetail = false;
                }
            } else {
                const float u = unit * .90f;
                auto p = ImGui::GetCursorScreenPos();
                const auto& active = pages[tab][selected[tab]];
                float w = ImGui::GetContentRegionAvail().x;
                // Reserve the search and close buttons before fitting either text label.
                const float textWidth = std::max(1.0f, w - 6.35f * u);
                label("Ship of Harkinian", {p.x,p.y+u*.85f}, textWidth*.65f, u*1.15f, white);
                std::string meta = active.title;
                if (countPage == active.header + "/" + active.section + "/" + active.title)
                    meta += "  /  " + std::to_string(rowCount) + (rowCount == 1 ? " item" : " items");
                label(searching ? "Search" : meta, {p.x+textWidth*.68f,p.y+u*.85f}, textWidth*.32f, u*.88f, paper,true);
                ImGui::SetCursorScreenPos({p.x+w-6*u,p.y});
                if (cell("Search",{2.8f*u,1.75f*u},searching, false, false, true)) {
                    searching = !searching;
                    searchQuery[0] = '\0';
                    key.clear();
                    inDetail = enterDetail = false;
                    focusSearch = searching;
                }
                label(ICON_FA_SEARCH,{p.x+w-6*u,p.y+.87f*u},2.8f*u,u,white,true);
                ImGui::SameLine();
                if (cell("Close",{2.8f*u,1.75f*u},false, false, false, true)) {
                    closeMenu(menu);
                }
                label(ICON_FA_TIMES,{p.x+w-2.9f*u,p.y+.87f*u},2.8f*u,u,white,true);
                if (searching) {
                    drawSearchPane(menu, u, std::max(2 * u, ImGui::GetContentRegionAvail().y - 1.6f * u));
                    auto footer = ImGui::GetCursorScreenPos();
                    label("Type to filter      D-pad / stick: navigate      A: select      B: back",
                          {footer.x, footer.y + .7f * u}, w, .76f * u, muted, true);
                } else {
                    navigation(u, (shortcuts & MobileShortcuts::Back) ? 0 : shortcuts);
                    ImGui::Spacing();
                    content(menu, pages[tab][selected[tab]], u, std::max(2*u,ImGui::GetContentRegionAvail().y-1.6f*u));
                    auto footer = ImGui::GetCursorScreenPos();
                    label("L / R: tabs      ZL / ZR: sub-tabs      D-pad / stick: navigate      A: select      B: back",
                          {footer.x,footer.y+.7f*u}, w, .76f*u, muted,true);
                }
            }
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor();
    }
};
} // namespace Ship
#endif
