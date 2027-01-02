#include "soh/SohGui/MobileMenuPages.h"
#include <cassert>
#include <map>

using Catalog = Ship::MobileMenuPages;

struct Registry {
    struct Entry {
        std::vector<std::string> sidebarOrder;
    };
    std::vector<std::string> order;
    std::map<std::string, Entry> entries;
    auto& GetMenuEntries() { return entries; }
    const auto& GetMenuOrder() const { return order; }

    void add(std::string header, std::string section) {
        if (!entries.count(header)) order.push_back(header);
        entries[header].sidebarOrder.push_back(section);
    }
};

int main() {
    for (float available : {320.f, 640.f, 1024.f, 1670.f, 2400.f}) {
        for (int count = 1; count <= 24; ++count) {
            for (float spacing : {4.f, 13.f, 32.f}) {
                const auto [gap, width] = Catalog::fitTabs(available, spacing, count);
                assert(width > 0 && gap >= 0 && gap <= spacing);
                const float used = width * count + gap * (count - 1);
                assert(used <= available + .001f && used >= available - .001f);
            }
        }
    }

    Registry menu;
    menu.add("Settings", "Search");
    menu.add("Settings", "General");
    menu.add("Settings", "Controller HUD");
    menu.add("Settings", "Touch Controls");
    menu.add("Settings", "Mod Menu");
    menu.add("Settings", "Notifications");
    menu.add("Settings", "Dual Screen");
    menu.add("Settings", "Graphics");
    menu.add("Enhancements", "Graphics");
    menu.add("Enhancements", "Timers");
    for (const auto* section : {"Gameplay Stats", "Time Splits", "Fixes", "Items", "Quality of Life", "Skips & Speed-ups"})
        menu.add("Enhancements", section);
    menu.add("Network", "Sail");

    Catalog catalog;
    std::vector<Catalog::Page> editors;
    catalog.refresh(menu, editors);
    const auto& system = catalog.pages[Catalog::System];
    assert(system[0].title == "General" && system[1].title == "Mods" && system[1].section == "Mod Menu");
    assert(catalog.pages[Catalog::Input].size() == 1);
    assert(catalog.pages[Catalog::Input].front().section == "Touch Controls");
    const auto& video = catalog.pages[Catalog::Video];
    assert(video.size() == 5);
    assert(video[0].title == "Display" && video[1].title == "Dual Screen" && video[2].title == "Visuals");
    assert(video[3].title == "HUD & Alerts" && video[4].title == "Controller HUD");
    assert(video[3].section == "Notifications");
    for (const auto& pages : catalog.pages)
        for (const auto& page : pages)
            assert(page.section != "Timers" && page.section != "Gameplay Stats" && page.section != "Time Splits");
    const auto& gameplay = catalog.pages[Catalog::Gameplay];
    assert(gameplay.size() == 5);
    assert(gameplay[0].title == "Quality of Life" && gameplay[1].title == "Remake Mode");
    assert(gameplay[1].section == "Quality of Life");
    assert(gameplay[2].title == "Items" && gameplay[3].title == "Fixes" && gameplay[4].title == "Skips & Speed");
    assert(system.size() == 3);

    // Verify all 14 Randomizer sidebars consolidate into 5 focused touch sub-tabs.
    Registry rando;
    rando.add("Settings", "General");
    for (const char* section : {
             "General", "Logic/Access", "Dungeons", "Shuffles", "Hints/Traps",
             "Starting Items", "Check Locations", "Tricks/Glitches", "Enemy Pools",
             "Plandomizer", "Item Tracker", "Entrance Tracker", "Check Tracker", "Hint Tracker",
         }) {
        rando.add("Randomizer", section);
    }
    catalog.refresh(rando, editors);
    const auto& randoTabs = catalog.pages[Catalog::Rando];
    assert(randoTabs.size() == 5);
    assert(randoTabs[0].title == "Play & Seed" && randoTabs[0].section == "General");
    assert(randoTabs[1].title == "World & Logic");
    assert(randoTabs[2].title == "Shuffles & Hints");
    assert(randoTabs[3].title == "Pools & Filters");
    assert(randoTabs[4].title == "Trackers & Tools");
    assert(catalog.randoPoolPages.size() == 4);
    assert(catalog.randoToolPages.size() == 5);
    rando.add("Randomizer", "Future Section");
    catalog.refresh(rando, editors);
    assert(randoTabs.size() == 6 && randoTabs.back().section == "Future Section");
}
