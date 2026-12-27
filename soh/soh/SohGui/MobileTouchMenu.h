#pragma once

#if defined(__ANDROID__) || (defined(__IOS__) && !defined(__TVOS__))
#include "Menu.h"
#include "TVControllerRows.h"
#include "MobileSettingsRows.h"
#include "soh/ShipInit.hpp"
#include <ship/window/gui/IconsFontAwesome4.h>
#include "MobileDialog.h"
#include "SohModals.h"
#include "soh/OTRGlobals.h"
#include <ship/window/gui/ConsoleWindow.h>

namespace SohGui {
extern std::shared_ptr<SohModalWindow> mModalWindow;
}
#include <array>

namespace Ship {
// Keep the Apple TV organization, but resolve pages against the live mobile
// registry so platform controls and newly registered pages remain accessible.
class MobileTouchMenu {
    using Row = SohTV::RowItem;
    using Kind = SohTV::RowKind;
    enum Tab { System, Video, Audio, Input, Gameplay, Modes, Cheats, Editor, Rando, Count };
    static constexpr const char* names[] = {
        "SYSTEM", "VIDEO", "AUDIO", "INPUT", "GAMEPLAY", "MODES", "CHEATS", "EDITOR", "RANDO"
    };
    struct Page {
        std::string header, section, title;
    };
    std::array<std::vector<Page>, Count> pages;
    std::array<size_t, Count> selected{};
    int tab = System;
    std::string lastPage, key;
    bool searching = false;
    std::string detailKey;
    std::string countPage;
    size_t rowCount = 0;
    static constexpr ImU32 paper = IM_COL32(220,235,255,255);
    static constexpr ImU32 muted = IM_COL32(186,207,239,255);
    static constexpr ImU32 white = IM_COL32_WHITE;
    static constexpr const char* icons[] = { ICON_FA_COG, ICON_FA_DESKTOP, ICON_FA_VOLUME_UP,
        ICON_FA_GAMEPAD, ICON_FA_STAR, ICON_FA_FIRE, ICON_FA_MAGIC, ICON_FA_PENCIL, ICON_FA_RANDOM };

    static Tab category(const std::string& header, const std::string& section) {
        if (header == "Randomizer") return Rando;
        if (header == "Settings") {
            if (section == "Presets") return Modes;
            if (section == "Audio") return Audio;
            if (section == "Mod Menu") return System;
            if (section == "Graphics" || section == "Dual Screen" || section == "Notifications") return Video;
            if (section == "Controls" || section == "Touch Controls" || section == "Controller HUD" ||
                section == "Input Viewer") return Input;
        }
        if (header == "Enhancements") {
            if (section == "Graphics" || section == "Timers") return Video;
            if (section == "Audio Editor") return Audio;
            if (section == "Cosmetics Editor") return Video;
            if (section == "Cheats") return Cheats;
            if (section == "Difficulty" || section == "Extra Modes" || section == "Minigames" ||
                section == "Presets") return Modes;
            return Gameplay;
        }
        return System;
    }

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

    void catalog(Menu& menu) {
        for (auto& group : pages) group.clear();
        for (const auto& header : menu.GetMenuOrder()) {
            auto& entry = menu.GetMenuEntries().at(header);
            for (const auto& section : entry.sidebarOrder) {
                if (section == "Search") continue;
                auto& group = pages[category(header, section)];
                std::string title = section;
                if (section == "Graphics") title = header == "Settings" ? "Display" : "Visuals";
                if (section == "Controls") title = "Bindings";
                if (section == "Audio") title = "Volumes";
                if (section == "Notifications") title = "HUD & Alerts";
                if (section == "Mod Menu") title = "Mods";
                if (section == "Skips & Speed-ups") title = "Skips & Speed";
                if (section == "Cheats") {
                    for (auto label : {"Resources", "World & Glitches", "Time & States"})
                        group.push_back({header, section, label});
                    title = "All Cheats";
                }
                if (header == "Dev Tools" && section != "General") continue;
                if (header == "Network" && group.size() && group.back().header == header) continue;
                if (header == "Dev Tools" || header == "Network") title = header;
                if (header == "Settings" && section == "General")
                    group.insert(group.begin(), {header, section, title});
                else
                    group.push_back({header, section, title});
                if (section == "Controls") group.push_back({header, section, "Sticks & Gyro"});
            }
        }
        // Match the tvOS default page order, retaining platform-specific controls after shared pages.
        auto prioritize = [&](Tab category, const std::vector<std::string>& order) {
            auto& group = pages[category];
            auto rank = [&](const Page& page) { return std::find(order.begin(),order.end(),page.title); };
            std::stable_sort(group.begin(),group.end(),[&](const Page& a, const Page& b){ return rank(a)<rank(b); });
        };
        for (const auto& sub : SohTV::editorTabs())
            pages[Editor].push_back({"Editor", "Save Editor", sub.title});
        prioritize(System, {"General", "Mods"});
        prioritize(Video, {"Display","Visuals","HUD & Alerts"});
        prioritize(Gameplay, {"Quality of Life","Items","Fixes","Skips & Speed"});
        prioritize(Modes, {"Difficulty","Minigames","Extra Modes","Presets"});
        if (pages[tab].empty()) tab = System;
        for (int i = 0; i < Count; i++)
            if (selected[i] >= pages[i].size()) selected[i] = 0;
    }

    void advance(int delta) {
        for (int i = 0; i < Count; i++) {
            tab = (tab + delta + Count) % Count;
            if (!pages[tab].empty()) break;
        }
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

    static bool cell(const char* id, ImVec2 size, bool selected, bool subtle = false, bool nav = false) {
        ImGui::PushID(id);
        auto p = ImGui::GetCursorScreenPos();
        bool pressed = ImGui::InvisibleButton("##cell", size, nav ? ImGuiButtonFlags_EnableNav : ImGuiButtonFlags_None);
        // A swipe that starts on a row scrolls its pane; releasing it must never flip a switch.
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0) && ImGui::GetScrollMaxY() > 0 &&
            std::abs(ImGui::GetMouseDragDelta().y) > ImGui::GetFontSize()*.35f) {
            ImGui::ClearActiveID();
            pressed = false;
        }
        bool focus = nav && ImGui::IsItemFocused() && ImGui::GetIO().NavVisible;
        auto dl = ImGui::GetWindowDrawList();
        float rounding = ImGui::GetFontSize() * .25f;
        ImVec2 end(p.x + size.x, p.y + size.y);
        dl->AddRectFilled(p, end, IM_COL32(255,255,255, selected ? 39 : ImGui::IsItemHovered() ? 24 : subtle ? 0 : 8), rounding);
        if (selected || focus) dl->AddRect(p, end, white, rounding, 0, focus ? 3 : 1.6f);
        ImGui::PopID();
        return pressed;
    }

    void navigation(float u) {
        auto& group = pages[tab];
        auto& index = selected[tab];
        bool shortcuts = !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) && !ImGui::IsAnyItemActive();
        if (shortcuts) {
            if (ImGui::IsKeyPressed(ImGuiKey_GamepadL2, false)) index = (index + group.size()-1) % group.size();
            if (ImGui::IsKeyPressed(ImGuiKey_GamepadR2, false)) index = (index + 1) % group.size();
            if (ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false)) advance(-1);
            if (ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false)) advance(1);
        }
        for (int level : {0,1}) {
            int count = level ? pages[tab].size() : Count;
            if (count < 2) continue;
            const float gap = ImGui::GetStyle().ItemSpacing.x;
            const float w = (ImGui::GetContentRegionAvail().x - gap*(count-1))/count;
            const float h = u * (level ? 1.88f : 2.1f);
            ImGui::PushID(level);
            for (int i = 0; i < count; ++i) {
                if (i) ImGui::SameLine();
                auto p = ImGui::GetCursorScreenPos();
                bool active = level ? selected[tab] == static_cast<size_t>(i) : tab == i;
                std::string title = level ? pages[tab][i].title : names[i];
                if (cell(title.c_str(), {w,h}, active, !level)) {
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
                    if (title == "Timers" || title == "Time & States") symbol = ICON_FA_CLOCK_O;
                    if (title == "Visuals") symbol = ICON_FA_MAGIC;
                    if (title == "Controller HUD") symbol = ICON_FA_DESKTOP;
                    title = std::string(symbol) + "  " + title;
                }
                label(title, {p.x + u*.2f,p.y+h*.5f}, w-u*.4f, u*.83f, active ? white : muted, true);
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

    std::vector<Row> buildRows(Menu& menu, const Page& page) {
        if (tab == Editor) return SohTV::editorTabs().at(selected[Editor]).builder(&menu);
        if (page.section == "Mod Menu") return SohTV::buildInstalledModsRows(false);
        if (page.title == "Bindings") return SohTV::buildControllerBindingsRows();
        if (page.title == "Sticks & Gyro") return SohTV::buildSticksAndGyroRows();
        std::vector<Row> rows;
        std::set<std::string> groups;
        if (page.title == "Resources") groups = {"Infinite...", "Items"};
        if (page.title == "World & Glitches") groups = {"Misc", "Glitch Aids", "Despawn Timers", "Speed Modifier"};
        if (page.title == "Time & States") groups = {"Time of Day", "Instant Age Change", "Save States", "Beta Quest"};
        SohTV::appendSidebarWidgets(rows, &menu, page.header, page.section, page.title, groups);
        std::erase_if(rows, [](auto& r) { return classicOnly(r.title) || r.kind == Kind::WindowToggle; });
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
            rows.front().group = "MENU";
            rows.front().symbol = "macwindow";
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
                rows.insert(rows.begin() + (quit ? 2 : 1), std::move(row));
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
            const bool back = ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false);
            const bool left = pressed(ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadLStickLeft);
            if (inDetail) {
                if (back || left) {
                    draftKey.clear();
                    inDetail = enterDetail = false;
                    ImGui::NavMoveRequestCancel();
                    ImGui::SetWindowFocus();
                }
            } else if (back) {
                menu.ToggleVisibility();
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
                        bool value = ok ? !row.boolValue : right;
                        setSwitch(row, value);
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
            if (toggle) pill({p.x+w-7.15f*u,p.y+u*.65f},u,r.boolValue);
            if (pressed && toggle) setSwitch(r, !r.boolValue);
        }
        scrollList();
    }

    void detail(Menu& menu, Row& r, float u) {
        auto p = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x;
        label(icon(r), {p.x,p.y+1.6f*u}, 3*u, 2.35f*u, white, true);
        label(r.title, {p.x+3.6f*u,p.y+1.6f*u}, width-3.7f*u, 1.39f*u, white);
        ImGui::Dummy({0,3.2f*u});
        if ((r.kind != Kind::BoolToggle && !r.subtitle.empty()) || r.disabled) {
            ImGui::TextWrapped("%s", r.disabled ? "Unavailable" : r.subtitle.c_str());
        }
        ImGui::PushStyleColor(ImGuiCol_Text, muted);
        ImGui::TextWrapped("%s", (r.disabled && !r.disabledReason.empty() ? r.disabledReason : r.tooltip).c_str());
        ImGui::PopStyleColor();
        if (draftKey != r.key) draftKey.clear();
        if (r.disabled) return;
        ImGui::Spacing();
        if (enterDetail) {
            ImGui::SetKeyboardFocusHere();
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
            if (ImGui::SliderInt("##saveAmount", &value, r.intMin, r.intMax, "%d", ImGuiSliderFlags_AlwaysClamp)) {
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
            if (ImGui::SliderInt("##amount", &v, r.intMin, r.intMax, "%d", ImGuiSliderFlags_AlwaysClamp))
                r.onSetInt(v);
            if (ImGui::Button("Reset to Default", {width,2*u})) r.onSetInt(r.intDefault);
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
            if (ImGui::Button(r.title.c_str(), {width,2*u}) ) run(r, false, r.onAction);
        } else if (r.widget && (r.embedded || r.kind == Kind::IntSlider || r.kind == Kind::FloatSlider)) {
            // Preserve SOH's exact ranges, step controls, shortcut capture and custom editors.
            auto widget = *r.widget;
            widget.sameLine = false;
            widget.preFunc = nullptr;
            menu.MenuDrawItem(widget, menu.GetMenuThemeColor());
        }
        scrollList();
    }

    void content(Menu& menu, const Page& page, float u, float height) {
        const std::string id = page.header + "/" + page.section + "/" + page.title;
        if (id != lastPage) {
            key.clear();
            draftKey.clear();
            if (page.section == "Mod Menu") ModMenu_Refresh();
            inDetail = enterDetail = false;
            lastPage = id;
        }
        ImGui::PushID(id.c_str());
        const float w = ImGui::GetContentRegionAvail().x;
        bool editors = page.header == "Dev Tools" || page.header == "Network" || page.header == "Randomizer" ||
                       page.section == "Input Viewer" ||
                       page.section == "Cosmetics Editor" || page.section == "Audio Editor" ||
                       page.section == "Presets" || page.section == "Dual Screen";
        if (editors) {
            auto& entry = menu.GetMenuEntries().at(page.header);
            ImGui::BeginChild("Editor", {0,height}, ImGuiChildFlags_NavFlattened);
            std::string section = page.section;
            if (page.header == "Dev Tools" || page.header == "Network") {
                const auto& sections = entry.sidebarOrder;
                auto& selected = editorPage[page.header];
                if (!entry.sidebars.contains(selected)) selected = section;
                ImGui::SetNextItemWidth(-1);
                if (ImGui::BeginCombo("##tool", selected.c_str())) {
                    for (auto& name : sections)
                        if (name != "Save Editor" && ImGui::Selectable(name.c_str(), selected == name)) selected = name;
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
            countPage = id;
            rowCount = rows.size();
            if (!rows.empty() && std::none_of(rows.begin(), rows.end(), [&](auto& r){return r.key == key;}))
                key = rows.front().key;
            auto p = ImGui::GetCursorScreenPos();
            ImGui::BeginChild("Options", {w*.505f,height}, ImGuiChildFlags_NavFlattened);
            if (rows.empty()) ImGui::TextUnformatted("No settings available.");
            rowList(rows,u,menu);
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
    std::map<std::string,std::string> editorPage;
  public:
    void draw(Menu& menu, WidgetInfo& search) {
        auto& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
        if (previousFrame + 1 != ImGui::GetFrameCount()) {
            capture = nullptr;
            lastPage.clear();
            draftKey.clear();
            inDetail = enterDetail = searching = false;
        }
        previousFrame = ImGui::GetFrameCount();
        SohTV::g_begin_capture = [this](const std::string& title, std::function<bool()> fn) {
            capture = std::move(fn);
            captureTitle = title;
            armed = ImGui::GetTime() + .35;
            deadline = armed + 12;
        };
        if (pages[System].empty()) catalog(menu);
        if (pages[tab].empty()) return;
        const auto* viewport = ImGui::GetMainViewport();
        SohGui::MobileDialog card(OTRGlobals::Instance->fontStandardLargest, true);
        const float unit = ImGui::GetFontSize();
        ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, {0.5f, 0.5f});
        ImGui::SetNextWindowSize({viewport->WorkSize.x * 0.9167f, viewport->WorkSize.y * 0.898f});
        // The gradient is the only background layer, including at 0% opacity.
        ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0,0,0,0));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {unit * 0.28f, unit * 0.32f});
        ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, unit*.55f);
        const bool visible = ImGui::Begin("SOH Settings##Mobile", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoDocking);
        if (visible) {
            card.drawBackdrop();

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
                label("SHIP OF HARKINIAN  /  SETTINGS", {p.x,p.y+u*.85f}, w*.55f, u*1.15f, white);
                std::string meta = active.title;
                if (countPage == active.header + "/" + active.section + "/" + active.title)
                    meta += "  /  " + std::to_string(rowCount) + (rowCount == 1 ? " item" : " items");
                label(searching ? "Search" : meta, {p.x+w*.60f,p.y+u*.85f}, w*.24f, u*.88f, paper,true);
                ImGui::SetCursorScreenPos({p.x+w-6*u,p.y});
                if (cell("Search",{2.8f*u,1.75f*u},searching)) searching = !searching;
                label(ICON_FA_SEARCH,{p.x+w-6*u,p.y+.87f*u},2.8f*u,u,white,true);
                ImGui::SameLine();
                if (cell("Close",{2.8f*u,1.75f*u},false)) {
                    menu.ToggleVisibility();
                    if (!Ship::Context::GetRawInstance()->GetWindow()->GetGui()->GetMenuOrMenubarVisible())
                        ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
                }
                label(ICON_FA_TIMES,{p.x+w-2.9f*u,p.y+.87f*u},2.8f*u,u,white,true);
                if (searching) {
                    ImGui::BeginChild("SearchResults");
                    menu.MenuDrawItem(search, menu.GetMenuThemeColor());
                    ImGui::EndChild();
                } else {
                    navigation(u);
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
