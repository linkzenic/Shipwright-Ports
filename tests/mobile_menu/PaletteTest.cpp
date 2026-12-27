#include "soh/SohGui/MobileMenuPalette.h"
#include <cassert>
#include <cstring>

static int follow = -1;
static int theme = UIWidgets::Red;
static float opacity = 0.35f;

int32_t CVarGetInteger(const char* name, int32_t fallback) {
    if (!strcmp(name, CVAR_SETTING("Menu.FollowClassicColors"))) return follow < 0 ? fallback : follow;
    assert(!strcmp(name, CVAR_SETTING("Menu.Theme")));
    return theme;
}

float CVarGetFloat(const char* name, float fallback) {
    assert(!strcmp(name, CVAR_SETTING("Menu.BackgroundOpacity")));
    return opacity;
}

int main() {
    using Palette = SohGui::MobileMenuPalette;
    const auto original = Palette::current();
    assert(original.top.w == 1 && original.bottom.w == 1 && original.bottom.z == .55f);
    assert(Palette::widgetTheme() == UIWidgets::LightBlue);
    for (theme = UIWidgets::Red; theme <= UIWidgets::DarkGray; ++theme) {
        for (float value : {0.f, .35f, .85f, 1.f}) {
            opacity = value;
            follow = 1;
            assert(Palette::widgetTheme() == theme);
            const auto selected = Palette::current();
            assert(selected.top.w == value && selected.bottom.w == value && selected.accent.w == 1);
            follow = 0;
            assert(Palette::widgetTheme() == UIWidgets::LightBlue);
            assert(Palette::current().top.w == 1 && Palette::current().bottom.z == original.bottom.z);
            follow = 1;
            assert(Palette::current().top.w == value && Palette::widgetTheme() == theme);
        }
    }
    theme = 12345;
    opacity = 2.f;
    assert(Palette::widgetTheme() == UIWidgets::LightBlue && Palette::current().bottom.w == 1);
}
