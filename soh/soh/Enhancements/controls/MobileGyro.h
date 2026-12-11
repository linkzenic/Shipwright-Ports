#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace MobileGyro {
struct Source {
    int instance;
    std::string key;
    std::string name;
};
inline const Source* Resolve(const std::vector<Source>& sources, const std::string& key, int instance,
                             bool requireInstance = false) {
    const Source* selected = nullptr;
    int matches = 0;
    for (const auto& source : sources) {
        if (source.key == key || (key.empty() && sources.size() == 1)) {
            ++matches;
            if (!selected || source.instance == instance)
                selected = &source;
        }
    }
    return selected && ((!requireInstance && matches == 1) || selected->instance == instance) ? selected : nullptr;
}
#if defined(__ANDROID__) || defined(__IOS__) || defined(__TVOS__)
bool NeedsControllerSelection(uint8_t port);
bool BuiltinAvailable();
bool UsesController(uint8_t port);
std::vector<Source> Sources();
void Ensure(uint8_t port);
bool Enabled(uint8_t port);
void Enable(uint8_t port, bool enabled);
std::string SelectedName(uint8_t port);
void Select(uint8_t port, const Source* source);
bool Read(uint8_t port, float& pitch, float& yaw);
#endif
} // namespace MobileGyro
