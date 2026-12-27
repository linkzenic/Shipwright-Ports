"""Guard Modern defaults without replacing saved layout or binding choices."""
from pathlib import Path
import re

root = Path(__file__).resolve().parents[2]
header = (root / 'soh/soh/Enhancements/controls/TouchHudBindings.h').read_text()
assert 'constexpr int DefaultStyle = 3;' in header
for name in ('ControllerHud.cpp', 'TouchHud.cpp'):
    source = (root / 'soh/soh/Enhancements/controls' / name).read_text()
    assert not re.search(r'CVAR_SETTING\("TouchControls.Style"\),\s*0', source)
boot = (root / 'soh/soh/Enhancements/bootcommands.c').read_text()
assert 'SOHiOS_ConfigureIntegratedTouch(TouchHud_GetStyle(),' in boot
touch = (root / 'soh/soh/Enhancements/controls/TouchHud.cpp').read_text()
assert 'return CVarGetInteger(CVAR_SETTING("TouchControls.Style"), TouchHud::DefaultStyle);' in touch
menu = (root / 'soh/soh/SohGui/SohMenuSettings.cpp').read_text()
assert '.DefaultIndex(TouchHud::DefaultStyle).ComboMap(touchStyleMap)' in menu
assert not re.search(r'CVAR_SETTING\("TouchControls.Style"\),\s*0', menu)
activity = (root / 'Android/app/src/main/java/com/dishii/soh/MainActivity.java').read_text()
assert 'getInt("integratedTouchMode", 0)' not in activity
assert activity.count('getInt("integratedTouchMode", 3)') == 2
hud = (root / 'soh/soh/Enhancements/controls/ControllerHud.cpp').read_text()
assert 'ControllerHud.BindingsVersion' not in hud
assert 'CVarSetInteger(kPreset, 1)' not in hud
assert 'return CVarGetInteger(kPreset, 0) != 0;' in hud
gui = root / 'soh/soh/SohGui'
preference = (gui / 'MobileMenuPreference.h').read_text()
assert 'Key = CVAR_SETTING("Menu.UseTVLayout")' in preference
assert 'DefaultEnabled = true;' in preference
assert 'CVarGetInteger(Key, DefaultEnabled)' in preference
assert '.CVar(MobileMenuPreference::Key)' in menu
assert '.DefaultValue(MobileMenuPreference::DefaultEnabled)' in menu
for source in (touch, (gui / 'Menu.cpp').read_text(), (gui / 'SohMenu.cpp').read_text()):
    assert 'MobileMenuPreference::Enabled()' in source
    assert 'Menu.UseTVLayout' not in source
print('PASS: Modern controls and Mobile Touch Menu defaults; no forced preference migration')
