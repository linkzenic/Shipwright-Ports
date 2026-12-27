// Included by debugSaveEditor.cpp. Only Tick runs against live game state.
// UIKit receives copies of values, never game pointers or mutation callbacks.
#include "TVSaveEditor.h"
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include <mutex>
#include <tuple>

namespace TVSave {
namespace {
struct Edit {
    uint64_t session;
    int category;
    std::string key;
    int value;
};
std::mutex gate;
Page snapshot;
int requested = -1;
bool refresh = true;
std::vector<Edit> pending;

Page build(int category, uint64_t session, const Edit* edit) {
    Page page{session, category};
    auto field = [&](Field f, auto write) {
        if (edit && edit->key == f.key() && edit->value >= f.min && edit->value <= f.max)
            write(edit->value);
        page.fields.push_back(std::move(f));
    };
    auto number = [&](std::string group, std::string label, int value, int min, int max, auto write) {
        field({group, label, Type::Number, value, min, max}, write);
    };
    auto toggle = [&](std::string group, std::string label, bool value, auto write) {
        field({group, label, Type::Toggle, value, 0, 1}, write);
    };
    auto choice = [&](std::string group, std::string label, int index, std::vector<std::string> labels, auto write) {
        field({group, label, Type::Choice, index, 0, int(labels.size())-1, std::move(labels)}, write);
    };
    auto& save = gSaveContext;
    auto& inv = save.inventory;
    if (category == General) {
        number("HEALTH", "Heart Containers", save.healthCapacity / 16, 1, 20, [&](int v) {
            save.healthCapacity = v * 16;
            save.health = std::min(save.health, save.healthCapacity);
        });
        number("HEALTH", "Health (quarter hearts)", save.health / 4, 1, save.healthCapacity / 4,
               [&](int v) { save.health = v * 4; });
        toggle("HEALTH", "Double Defense", save.isDoubleDefenseAcquired, [&](int v) {
            save.isDoubleDefenseAcquired = v;
            inv.defenseHearts = v ? 20 : 0;
        });
        choice("MAGIC", "Magic Meter", save.magicLevel, {"None", "Single", "Double"}, [&](int v) {
            save.magicLevel = v;
            save.isMagicAcquired = v > 0;
            save.isDoubleMagicAcquired = v == 2;
            save.magicCapacity = v * 0x30;
            save.magic = std::min<int>(save.magic, save.magicCapacity);
        });
        if (save.magicCapacity > 0)
            number("MAGIC", "Magic", save.magic, 0, save.magicCapacity, [&](int v) { save.magic = v; });
        choice("RUPEES", "Wallet", CUR_UPG_VALUE(UPG_WALLET),
               {"Child (99)", "Adult (200)", "Giant (500)", "Tycoon (999)"}, [&](int v) {
            Inventory_ChangeUpgrade(UPG_WALLET, v);
            save.rupees = std::min<int>(save.rupees, CUR_CAPACITY(UPG_WALLET));
        });
        number("RUPEES", "Rupees", save.rupees, 0, CUR_CAPACITY(UPG_WALLET), [&](int v) { save.rupees = v; });
        number("PROGRESS", "Deaths", save.deaths, 0, 999, [&](int v) { save.deaths = v; });
    } else if (category == Inventory) {
        static constexpr int items[] = { ITEM_STICK, ITEM_NUT, ITEM_BOMB, ITEM_BOW, ITEM_ARROW_FIRE, ITEM_DINS_FIRE,
            ITEM_SLINGSHOT, ITEM_OCARINA_FAIRY, ITEM_BOMBCHU, ITEM_HOOKSHOT, ITEM_ARROW_ICE, ITEM_FARORES_WIND,
            ITEM_BOOMERANG, ITEM_LENS, ITEM_BEAN, ITEM_HAMMER, ITEM_ARROW_LIGHT, ITEM_NAYRUS_LOVE };
        // Indexed by inventory slot, independent of the displayed item language.
        static constexpr const char* descriptions[] = {
            "A wooden stick that can carry fire or be used as a weapon.",
            "Stuns nearby enemies with a bright flash.",
            "Explosives that break cracked walls. The bomb bag determines carrying capacity.",
            "Fires arrows. The quiver determines how many arrows Link can carry.",
            "Uses magic to fire a burning arrow from the bow.",
            "Uses magic to surround Link with a burst of fire.",
            "Fires Deku Seeds. The bullet bag determines how many seeds Link can carry.",
            nullptr, // Ocarina variants
            "A moving explosive that travels along floors and walls.",
            nullptr, // Hookshot variants
            "Uses magic to fire a freezing arrow from the bow.",
            "Creates a warp point inside a dungeon and lets Link return to it.",
            "Retrieves distant items and stuns certain enemies.",
            "Uses magic to reveal hidden objects and passages.",
            "Plant these in soft soil as a child to grow platforms for adult Link.",
            "Smashes obstacles and activates heavy switches.",
            "Uses magic to fire an arrow of light from the bow.",
            "Uses magic to shield Link from damage for a short time.",
        };
        static_assert(std::size(descriptions) == std::size(items));
        for (int slot = 0; slot <= SLOT_TRADE_CHILD; ++slot) {
            int first = slot < SLOT_BOTTLE_1 ? items[slot] : ITEM_BOTTLE;
            int last = first;
            std::string title;
            if (slot == SLOT_OCARINA) { title = "Ocarina"; last = ITEM_OCARINA_TIME; }
            else if (slot == SLOT_HOOKSHOT) { title = "Hookshot"; last = ITEM_LONGSHOT; }
            else if (slot == SLOT_TRADE_ADULT) { title = "Adult Trade"; first = ITEM_POCKET_EGG; last = ITEM_CLAIM_CHECK; }
            else if (slot == SLOT_TRADE_CHILD) { title = "Child Trade"; first = ITEM_WEIRD_EGG; last = ITEM_SOLD_OUT; }
            else if (slot >= SLOT_BOTTLE_1) { title = "Bottle " + std::to_string(slot-SLOT_BOTTLE_1+1); last = ITEM_POE; }
            else title = SohUtils::GetItemName(first);
            int current = inv.items[slot];
            int index = current == ITEM_NONE ? 0 : current >= first && current <= last ? current-first+1 : -1;
            if (index < 0) {
                page.fields.push_back({"ITEMS", title, Type::Info, 0, 0, 0, {"Custom item"}});
                continue;
            }
            auto setItem = [&](int v) {
                inv.items[slot] = v ? first + v - 1 : ITEM_NONE;
                SyncButtonItemsForSlot(slot);
            };
            if (first == last) {
                toggle("ITEMS", title, current == first, setItem);
                page.fields.back().description = descriptions[slot];
            } else {
                std::vector<std::string> labels{"None"};
                for (int i = first; i <= last; ++i) labels.emplace_back(SohUtils::GetItemName(i));
                choice("ITEMS", title, index, std::move(labels), setItem);
            }
        }
        for (auto [slot, capacity] : { std::pair<int,int>{SLOT_STICK, CUR_CAPACITY(UPG_STICKS)},
                {SLOT_NUT, CUR_CAPACITY(UPG_NUTS)}, {SLOT_BOMB, CUR_CAPACITY(UPG_BOMB_BAG)},
                {SLOT_BOW, CUR_CAPACITY(UPG_QUIVER)}, {SLOT_SLINGSHOT, CUR_CAPACITY(UPG_BULLET_BAG)},
                {SLOT_BOMBCHU, 50}, {SLOT_BEAN, 10} }) {
            if (inv.items[slot] != ITEM_NONE && capacity > 0)
                number("AMMO", SohUtils::GetItemName(items[slot]), inv.ammo[slot], 0, capacity,
                       [&](int v) { inv.ammo[slot] = v; });
        }
    } else if (category == Equipment) {
        static constexpr int gear[] = { ITEM_SWORD_KOKIRI, ITEM_SWORD_MASTER, ITEM_SWORD_BGS, ITEM_NONE,
            ITEM_SHIELD_DEKU, ITEM_SHIELD_HYLIAN, ITEM_SHIELD_MIRROR, ITEM_NONE,
            ITEM_TUNIC_KOKIRI, ITEM_TUNIC_GORON, ITEM_TUNIC_ZORA, ITEM_NONE,
            ITEM_BOOTS_KOKIRI, ITEM_BOOTS_IRON, ITEM_BOOTS_HOVER };
        for (int i = 0; i < int(std::size(gear)); ++i) {
            if (gear[i] == ITEM_NONE) continue;
            const int mask = 1 << i;
            auto title = SohUtils::GetItemName(gear[i]);
            if (CUR_EQUIP_VALUE(i/4) == (i%4)+1) {
                page.fields.push_back({"GEAR", title, Type::Info, 0, 0, 0, {"Equipped"}});
                continue;
            }
            toggle("GEAR", title, inv.equipment & mask, [&](int v) {
                if (v) inv.equipment |= mask;
                else inv.equipment &= ~mask;
            });
        }
        auto upgrade = [&](int id, const char* name, std::vector<std::string> labels) {
            choice("UPGRADES", name, CUR_UPG_VALUE(id), labels, [&](int v) { Inventory_ChangeUpgrade(id, v); });
        };
        upgrade(UPG_QUIVER, "Quiver", {"None", "30", "40", "50"});
        upgrade(UPG_BOMB_BAG, "Bomb Bag", {"None", "20", "30", "40"});
        upgrade(UPG_STRENGTH, "Strength", {"None", "Goron Bracelet", "Silver Gauntlets", "Golden Gauntlets"});
        upgrade(UPG_SCALE, "Scale", {"None", "Silver", "Golden"});
        upgrade(UPG_BULLET_BAG, "Bullet Bag", {"None", "30", "40", "50"});
        upgrade(UPG_STICKS, "Deku Sticks", {"None", "10", "20", "30"});
        upgrade(UPG_NUTS, "Deku Nuts", {"None", "20", "30", "40"});
    } else if (category == Quest) {
        for (int i = 0; i <= QUEST_SKULL_TOKEN; ++i) {
            const auto mask = 1u << i;
            toggle(i < 6 ? "MEDALLIONS" : i < 18 ? "SONGS" : "QUEST ITEMS", SohUtils::GetQuestItemName(i),
                   inv.questItems & mask, [&](int v) {
                if (v) inv.questItems |= mask;
                else inv.questItems &= ~mask;
            });
        }
        number("COLLECTIBLES", "Gold Skulltula Tokens", inv.gsTokens, 0, 100, [&](int v) { inv.gsTokens = v; });
        number("COLLECTIBLES", "Pieces of Heart", inv.questItems >> 28, 0, 3, [&](int v) {
            inv.questItems = (inv.questItems & 0x0FFFFFFFu) | (uint32_t(v) << 28);
        });
    } else if (category == Dungeons) {
        for (int scene = SCENE_DEKU_TREE; scene <= SCENE_INSIDE_GANONS_CASTLE; ++scene) {
            if (scene == 0x0C) continue;
            auto title = SohUtils::GetSceneName(scene);
            for (auto [mask, name] : {std::pair<int,const char*>{4,"Map"}, {2,"Compass"}, {1,"Boss Key"}}) {
                if (mask == 1 ? !DungeonHasBossKey(scene) : scene > SCENE_ICE_CAVERN) continue;
                toggle(title, name, inv.dungeonItems[scene] & mask, [&](int v) {
                    if (v) inv.dungeonItems[scene] |= mask;
                    else inv.dungeonItems[scene] &= ~mask;
                });
            }
            int maxKeys = GetMaxKeysForDungeon(scene);
            if (maxKeys > 0 && scene < int(std::size(inv.dungeonKeys)))
                number(title, "Small Keys", std::max<int>(0, inv.dungeonKeys[scene]), 0, maxKeys,
                       [&](int v) { inv.dungeonKeys[scene] = v; });
        }
    } else if (category == Flags) {
        for (int i = 0; i < int(gsMapping.size()); ++i) {
            number("GOLD SKULLTULA FLAGS", gsMapping[i], GET_GS_FLAGS(i), 0, 255, [&](int v) {
                auto& word = save.gsFlags[i >> 2];
                word = (uint32_t(word) & ~gGsFlagsMasks[i & 3]) | (uint32_t(v) << gGsFlagsShifts[i & 3]);
            });
        }
    } else if (category == PlayerInfo) {
        auto& pos = GET_PLAYER(gPlayState)->actor.world.pos;
        for (auto [name, axis] : {std::pair<const char*,float*>{"X", &pos.x}, {"Y", &pos.y}, {"Z", &pos.z}})
            number("POSITION", name, int(*axis), -32768, 32767, [&](int v) { *axis = float(v); });
    }
    return page;
}
} // namespace

Page Read(int category) {
    std::lock_guard lock(gate);
    refresh = true;
    requested = category;
    if (snapshot.category != category) return {0, -1, "Loading..."};
    return snapshot;
}

void Change(uint64_t session, int category, const std::string& key, int value) {
    std::lock_guard lock(gate);
    if (!session || session != snapshot.session || category != snapshot.category) return;
    for (auto& f : snapshot.fields) {
        if (f.key() == key && f.type != Type::Info && value >= f.min && value <= f.max) {
            f.value = value;
            pending.push_back({session, category, key, value});
            break;
        }
    }
}

void Tick(bool nativeMenuOpen) {
    using Identity = std::tuple<PlayState*, Player*, int, int>;
    static Identity previous{};
    static uint64_t generation = 0;
    static bool active = false;
    if (!nativeMenuOpen && !active) return;
    active = nativeMenuOpen;
    const bool loaded = GameInteractor::IsSaveLoaded() && gPlayState->state.running &&
                        GET_PLAYER(gPlayState)->actor.update && gPlayState->transitionTrigger == 0;
    const bool locked = CVarGetInteger(CVAR_SETTING("DisableChanges"), 0);
    const Identity current = loaded && !locked
        ? Identity{gPlayState, GET_PLAYER(gPlayState), gSaveContext.fileNum, gPlayState->sceneNum} : Identity{};
    std::lock_guard lock(gate);
    if (previous != current) {
        ++generation;
        previous = current;
        refresh = true;
    }
    if (!loaded || locked) {
        snapshot = {0, requested, locked ? "Disabled by Race Lockout." : "Load a game to edit the current save."};
    } else if (refresh || !pending.empty()) {
        for (const auto& edit : pending)
            if (edit.session == generation) build(edit.category, generation, &edit);
        snapshot = build(requested, generation, nullptr);
    }
    refresh = false;
    pending.clear();
    if (!nativeMenuOpen) {
        previous = {};
        requested = -1;
        snapshot = {};
        refresh = true;
    }
}
} // namespace TVSave
