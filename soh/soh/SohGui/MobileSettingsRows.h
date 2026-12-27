#pragma once
#include "TVSettingsRows.h"
#include "soh/Enhancements/debugger/TVSaveEditor.h"
#include "soh/Enhancements/mod_menu.h"
#include <cctype>

namespace SohTV {
// Native Installed Mods rows (reads/writes ModMenu directly!)
static std::vector<RowItem> buildInstalledModsRows(bool refresh = true) {
    if (refresh) ModMenu_Refresh();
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

    // Classic displays last-loaded first. Reverse only the view, never the saved archive order.
    for (size_t row = 0; row < enabled.size(); ++row) {
        const auto& file = enabled[enabled.size() - 1 - row];
        RowItem r;
        r.key = "native/mod/en/" + file;
        r.group = "ENABLED MODS";
        r.title = file;
        r.kind = RowKind::ActionList;
#ifdef __TVOS__
        r.subtitle = "Enabled  •  Priority #" + std::to_string(row + 1);
#else
        // U+00B7 is in the touch menu's Latin-1 atlas; U+2022 renders as '?'.
        r.subtitle = "Enabled  ·  Priority #" + std::to_string(row + 1);
#endif
        r.tooltip = "Mods higher in the list override those below them. Priority #1 is highest. "
                    "Restart Ship of Harkinian to apply changes.";
        r.symbol = "puzzlepiece.extension";

        if (row > 0) {
            r.actionOptions.push_back({
                "Move Up", false, true, false, "", "", "",
                [file]() { ModMenu_MoveEnabled(file, 1); }
            });
        }
        if (row + 1 < enabled.size()) {
            r.actionOptions.push_back({
                "Move Down", false, true, false, "", "", "",
                [file]() { ModMenu_MoveEnabled(file, -1); }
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
#ifdef __TVOS__
        empty.subtitle = "Upload .o2r or .otr mods via Apple TV File Transfer";
        empty.tooltip = "Go to SYSTEM → Saves & Transfer and turn on Web Upload Server to upload HD texture packs and mods from any browser on your home network.";
#else
        empty.tooltip = "Place .o2r or .otr mods in the mods folder inside your SOH data folder, then reopen this tab.";
#endif
        empty.symbol = "puzzlepiece.extension";
        out.push_back(std::move(empty));
    }

    return out;
}


// The UI retains only presentation values. Edits carry the current session ID back to the game thread.
static std::vector<RowItem> saveEditorRows(TVSave::Category category) {
    const auto page = TVSave::Read(category);
    if (page.fields.empty()) {
        RowItem status;
        const bool loading = page.category != category;
        status.key = loading ? "save/loading" : "save/status";
        status.title = loading ? "Loading..." : "Save Editor";
        status.kind = RowKind::Info;
        status.symbol = "square.and.pencil";
        status.tooltip = page.status;
        return {std::move(status)};
    }
    std::vector<RowItem> rows;
    for (const auto& f : page.fields) {
        RowItem r;
        r.key = "save/field/" + std::to_string(page.session) + "/" + std::to_string(category) + "/" + f.key();
        r.title = f.title;
        r.group = f.group;
        r.symbol = "square.and.pencil";
        r.tooltip = "Save in-game to keep changes.";
        if (category == TVSave::Flags) r.tooltip = "Raw area bitmask. This does not adjust the token count.";
        if (category == TVSave::PlayerInfo) r.tooltip = "Moving Link can place him outside the playable area.";
        auto write = [session = page.session, section = category, key = f.key()](int v) {
            TVSave::Change(session, section, key, v);
        };
        switch (f.type) {
            case TVSave::Type::Info:
                r.kind = RowKind::Info;
                r.subtitle = f.choices.front();
                r.tooltip = "This item cannot be changed here.";
                break;
            case TVSave::Type::Toggle:
                r.kind = RowKind::BoolToggle;
                r.boolValue = f.value != 0;
                if (!f.description.empty()) r.tooltip = f.description;
                else if (category == TVSave::Equipment) r.tooltip = "Adds or removes this piece of equipment without equipping it.";
                else if (category == TVSave::Quest) r.tooltip = "Marks this quest item as collected or missing on the Quest Status screen.";
                else if (category == TVSave::Dungeons) r.tooltip = "Sets whether Link owns this item in " + f.group + ".";
                else if (category == TVSave::General) r.tooltip = "Double Defense halves the damage Link takes.";
                r.onToggle = write;
                break;
            case TVSave::Type::Choice:
                r.kind = RowKind::ComboChoice;
                r.choiceLabels = f.choices;
                r.selectedChoiceIndex = std::clamp(f.value, 0, f.max);
                r.subtitle = f.value == r.selectedChoiceIndex ? f.choices[f.value] : "Custom";
                r.onChoose = write;
                break;
            case TVSave::Type::Number:
                r.kind = RowKind::IntSlider;
                r.intMin = f.min;
                r.intMax = f.max;
                r.intValue = r.intDefault = f.value;
                r.intFormatter = [](int v) { return std::to_string(v); };
                r.subtitle = r.intFormatter(f.value);
                r.onSetInt = write;
                break;
        }
        rows.push_back(std::move(r));
    }
    return rows;
}

static SubTabDef editorTab(const char* title, const char* symbol, TVSave::Category category) {
    return {title, symbol, [category](Ship::Menu*) { return saveEditorRows(category); }, true};
}

// Normalize across the entire native catalog, including dynamically registered settings.
// Keep the original index-based callback: the underlying keys need not be 0 and 1.
static void normalizeSwitch(RowItem& row) {
    if (row.kind != RowKind::ComboChoice || row.choiceLabels.size() != 2 || !row.onChoose ||
        row.selectedChoiceIndex < 0 || row.selectedChoiceIndex > 1) return;
    auto polarity = [](std::string label) {
        for (auto& c : label) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (label == "on" || label == "enabled" || label == "yes" || label == "true") return 1;
        if (label == "off" || label == "disabled" || label == "no" || label == "false" || label == "none") return 0;
        return -1;
    };
    int a = polarity(row.choiceLabels[0]), b = polarity(row.choiceLabels[1]);
    if (a < 0 || b < 0 || a == b) return;
    row.kind = RowKind::BoolToggle;
    row.boolValue = row.selectedChoiceIndex == b;
    row.onToggle = [choose = std::move(row.onChoose), onIndex = b](bool on) {
        choose(on ? onIndex : 1 - onIndex);
    };
}

static bool saveNumber(const RowItem& row) {
    return row.kind == RowKind::IntSlider && row.key.starts_with("save/field/");
}


static const std::vector<SubTabDef>& editorTabs() {
    static const std::vector<SubTabDef> tabs = {
        editorTab("General", "heart", TVSave::General),
        editorTab("Inventory", "bag", TVSave::Inventory),
        editorTab("Equipment", "shield", TVSave::Equipment),
        editorTab("Quest Status", "scroll", TVSave::Quest),
        editorTab("Dungeon Items", "key", TVSave::Dungeons),
        editorTab("Flags", "flag", TVSave::Flags),
        editorTab("Player", "person", TVSave::PlayerInfo),
    };
    return tabs;
}
} // namespace SohTV
