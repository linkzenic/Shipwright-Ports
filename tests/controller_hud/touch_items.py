"""Exercise production item routing while touch replaces controller HUD artwork."""
import argparse, subprocess, re
from pathlib import Path
root = Path(__file__).resolve().parents[2]
p = argparse.ArgumentParser()
p.add_argument('--scratch', type=Path, required=True)
a = p.parse_args()
s = (root/'soh/soh/Enhancements/controls/ControllerHud.cpp').read_text()
def function(name):
    start = re.search(r'^(?:static int |extern \"C\" (?:int|uint16_t|uint8_t) )' + re.escape(name), s, re.M).start()
    brace = s.index('{', start)
    depth=1; end=brace+1
    while depth:
        depth += (s[end]=='{')-(s[end]=='}'); end+=1
    return s[start:end]
fixture = r'''
#define CVAR_PREFIX_SETTING "gSettings"
#include <cassert>
#include <cstdint>
#include <cstring>
#include "soh/Enhancements/controls/TouchHudBindings.h"
#include "soh/Enhancements/controls/ControllerHudLayout.h"
int selected=0, touchStyle=3; bool touch=false;
constexpr const char* kStyle="style";
int CVarGetInteger(const char* key,int) { return !strcmp(key,kStyle) ? selected : touchStyle; }
int TouchHud_IsActive() { return touch; }
int SelectedStyle() { return touch ? 0 : selected; }
constexpr int ITEM_NONE=255, ITEM_OCARINA_FAIRY=7, ITEM_OCARINA_TIME=8;
constexpr int BTN_DUP=0x800, BTN_DDOWN=0x400, BTN_DLEFT=0x200, BTN_DRIGHT=0x100;
int inventory=ITEM_OCARINA_FAIRY;
#define INV_CONTENT(x) inventory
struct { struct { uint8_t buttonItems[8]; } equips; } gSaveContext{};
struct Play { struct { struct { int ocarina=0; } restrictions; } interfaceCtx; } play;
Play* gPlayState=&play;
bool JumpReplacesItem(int) { return false; }
uint8_t QuickSelect_Item(int, uint8_t original) { return original; }
extern "C" int ControllerHud_OcarinaSlot();
@FUNCTIONS@
int main() {
 for (int style=0; style<=2; ++style) {
  selected=style;
  for (touchStyle=1;touchStyle<=3;++touchStyle) for (int active=0; active<=1; ++active) {
   touch=active;
   int itemStyle = touch && touchStyle != 3 ? 0 : style;
   assert(ControllerHud_OcarinaSlot()==ControllerHud::OcarinaSlot(itemStyle));
   for(int slot=0;slot<8;++slot) gSaveContext.equips.buttonItems[slot]=20+slot;
   gSaveContext.equips.buttonItems[2]=ITEM_OCARINA_FAIRY;
   for(int use=0;use<=1;++use) for(int slot=0;slot<8;++slot) {
    int expected=gSaveContext.equips.buttonItems[slot];
    if(itemStyle) {
     if(slot==ControllerHud::OcarinaSlot(itemStyle)) expected=inventory;
     else if(slot==7 || expected==ITEM_OCARINA_FAIRY) expected=ITEM_NONE;
    }
    assert(ControllerHud_EffectiveItem(slot,gSaveContext.equips.buttonItems[slot],use)==expected);
   }
   if(itemStyle) {
    inventory=ITEM_NONE;
    assert(ControllerHud_EffectiveItem(ControllerHud_OcarinaSlot(),20,0)==ITEM_NONE);
    inventory=ITEM_OCARINA_TIME; play.interfaceCtx.restrictions.ocarina=1;
    assert(ControllerHud_EffectiveItem(ControllerHud_OcarinaSlot(),20,1)==ITEM_NONE);
    assert(ControllerHud_EffectiveItem(ControllerHud_OcarinaSlot(),20,0)==ITEM_OCARINA_TIME);
    play.interfaceCtx.restrictions.ocarina=0; inventory=ITEM_OCARINA_FAIRY;
   }
  }
 }
}
'''
names=['ItemStyle()', 'ControllerHud_RestorationUtilities()', 'ControllerHud_ItemHidden(int slot)', 'ControllerHud_OcarinaSlot()', 'ControllerHud_AssignableDpadButtons()', 'ControllerHud_EffectiveItem(int slot,']
fixture=fixture.replace('@FUNCTIONS@','\n'.join(function(n) for n in names))
a.scratch.mkdir(parents=True,exist_ok=True)
cpp=a.scratch/'touch_items.cpp'; binary=a.scratch/'touch_items'
cpp.write_text(fixture)
subprocess.run(['c++','-std=c++17','-I',str(root/'soh'),str(cpp),'-o',str(binary)],check=True)
subprocess.run([str(binary)],check=True)
print('PASS: Modern preserves Original/PR/WW item slots; N64/GameCube remain independent; Ocarina display/use, duplicates, ownership and restrictions verified')
