#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace TVSave {
enum class Type { Toggle, Number, Choice, Info };
struct Field {
    std::string group, title;
    Type type;
    int value, min, max;
    std::vector<std::string> choices;
    std::string description;
    std::string key() const { return group + "/" + title; }
};
struct Page {
    uint64_t session = 0;
    int category = -1;
    std::string status;
    std::vector<Field> fields;
};
enum Category { General, Inventory, Equipment, Quest, Dungeons, Flags, PlayerInfo };
Page Read(int category);
void Change(uint64_t session, int category, const std::string& key, int value);
void Tick(bool nativeMenuOpen);
}
