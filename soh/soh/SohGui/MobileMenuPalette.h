#pragma once

#include "UIWidgets.hpp"
#include "soh/cvar_prefixes.h"
#include <algorithm>

namespace SohGui {
struct MobileMenuPalette {
    ImVec4 top, bottom, accent;

    static constexpr auto FollowKey = CVAR_SETTING("Menu.FollowClassicColors");
    static bool followsClassic() { return CVarGetInteger(FollowKey, 0) != 0; }

    static UIWidgets::Colors widgetTheme() {
        using namespace UIWidgets;
        if (!followsClassic()) return Colors::LightBlue;
        int theme = CVarGetInteger(CVAR_SETTING("Menu.Theme"), Colors::LightBlue);
        if (theme < Colors::Red || theme > Colors::DarkGray) theme = Colors::LightBlue;
        return static_cast<Colors>(theme);
    }

    static MobileMenuPalette current() {
        const auto theme = widgetTheme();
        const auto& c = UIWidgets::ColorValues.at(theme);
        const float opacity = followsClassic()
            ? std::clamp(CVarGetFloat(CVAR_SETTING("Menu.BackgroundOpacity"), 0.85f), 0.f, 1.f) : 1.f;
        // Keep white text legible over the brighter classic colors. Only the backdrop fades.
        if (theme == UIWidgets::Colors::LightBlue) {
            return { { .025f, .075f, .23f, opacity }, { .045f, .23f, .55f, opacity }, { .12f, .39f, .80f, 1 } };
        }
        return { { .025f + .25f*c.x, .025f + .25f*c.y, .025f + .25f*c.z, opacity },
                 { .045f + .63f*c.x, .045f + .63f*c.y, .045f + .63f*c.z, opacity },
                 { .12f + .78f*c.x, .12f + .78f*c.y, .12f + .78f*c.z, 1 } };
    }
};
} // namespace SohGui
