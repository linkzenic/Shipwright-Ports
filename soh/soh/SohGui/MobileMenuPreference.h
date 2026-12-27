#pragma once

#if defined(__ANDROID__) || (defined(__IOS__) && !defined(__TVOS__))
#include "soh/cvar_prefixes.h"
#include <libultraship/bridge/consolevariablebridge.h>

namespace MobileMenuPreference {
// Keep the original key so an explicit Classic selection survives updates.
inline constexpr auto Key = CVAR_SETTING("Menu.UseTVLayout");
inline constexpr bool DefaultEnabled = true;

inline bool Enabled() {
    return CVarGetInteger(Key, DefaultEnabled) != 0;
}
} // namespace MobileMenuPreference
#endif
