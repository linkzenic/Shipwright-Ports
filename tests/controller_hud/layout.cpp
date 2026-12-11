#include "soh/soh/Enhancements/controls/ControllerHudLayout.h"
#include <cassert>
#include <initializer_list>

int main() {
  static_assert(ControllerHud::VisualStyle(ControllerHud::Restoration, true) == ControllerHud::Restoration);
  static_assert(ControllerHud::VisualStyle(ControllerHud::WindWaker, true) == ControllerHud::WindWaker);
  static_assert(ControllerHud::PausePosition({31, 43, 14}, ControllerHud::Restoration, 4, true).x == 181);
  static_assert(ControllerHud::PausePosition({29, 43, 16}, ControllerHud::WindWaker, 4, true).x == 172);
  static_assert(ControllerHud::PausePosition({29, 43, 16}, ControllerHud::WindWaker, 4, true).y == 5);
  static_assert(ControllerHud::PausePosition({267, 58, 14}, ControllerHud::WindWaker, 0, true).x == 224);
  static_assert(ControllerHud::PausePosition({267, 58, 14}, ControllerHud::WindWaker, 0, true).y == 40);
  static_assert(ControllerHud::PausePosition({31, 43, 14}, ControllerHud::Restoration, 4, false).x == 31);
  static_assert(ControllerHud::VisualStyle(ControllerHud::Restoration, false) == ControllerHud::Restoration);
  static_assert(ControllerHud::VisualStyle(ControllerHud::WindWaker, false) == ControllerHud::WindWaker);
  static_assert(!ControllerHud::DpadNavi(ControllerHud::Original));
  static_assert(ControllerHud::DpadNavi(ControllerHud::Restoration));
  static_assert(ControllerHud::DpadNavi(ControllerHud::WindWaker));
  static_assert(ControllerHud::OcarinaSlot(ControllerHud::Original) == -1);
  static_assert(ControllerHud::OcarinaSlot(ControllerHud::Restoration) == 6);
  static_assert(ControllerHud::OcarinaSlot(ControllerHud::WindWaker) == 4);
  static_assert(!ControllerHud::CompactMagicBar(ControllerHud::Original));
  static_assert(ControllerHud::CompactMagicBar(ControllerHud::Restoration));
  static_assert(ControllerHud::CompactMagicBar(ControllerHud::WindWaker));
  for (int style : {ControllerHud::Restoration, ControllerHud::WindWaker}) {
    for (int slot = 0; slot < 10; ++slot) {
      const auto plate = ControllerHud::Plate(style, slot);
      const auto item = ControllerHud::Item(style, slot);
      assert(plate.size > 0 && item.size > 0);
      assert(plate.x >= 0 && plate.x + plate.size <= 320);
      assert(plate.y >= 0 && plate.y + plate.size <= 240);
      if (style == ControllerHud::Restoration && slot == 3) {
        assert(item.x == 285 && item.y == 16 && item.size == 15);
        continue;
      }
      if (style == ControllerHud::WindWaker && slot < 4) {
        assert(item.size == 16);
        continue;
      }
      assert(item.x >= plate.x && item.y >= plate.y);
      assert(item.x + item.size <= plate.x + plate.size);
      assert(item.y + item.size <= plate.y + plate.size);
    }
    assert(ControllerHud::Plate(style, -1).size == 0);
    assert(ControllerHud::Plate(style, 10).size == 0);
    for (int a : {0, 1, 2, 9}) {
      for (int b : {0, 1, 2, 9}) {
        if (a >= b) continue;
        const auto x = ControllerHud::Plate(style, a);
        const auto y = ControllerHud::Plate(style, b);
        const int dx = 2 * (x.x - y.x) + x.size - y.size;
        const int dy = 2 * (x.y - y.y) + x.size - y.size;
        assert(dx * dx + dy * dy >= (x.size + y.size) * (x.size + y.size));
      }
    }
  }
  assert(ControllerHud::Plate(ControllerHud::Restoration, 4).y == 43);
  assert(ControllerHud::Plate(ControllerHud::Restoration, 7).x == 44);
  constexpr ControllerHud::Rect restoration[] = {
    {262,48,16}, {250,36,16}, {262,24,16}, {286,23,17}, {31,43,14},
    {31,69,14}, {18,56,14}, {44,56,14}, {239,12,18}, {274,36,16}
  };
  for (int slot = 0; slot < 10; ++slot) {
    const auto actual = ControllerHud::Plate(ControllerHud::Restoration, slot);
    assert(actual.x == restoration[slot].x && actual.y == restoration[slot].y && actual.size == restoration[slot].size);
  }
  assert(ControllerHud::Plate(ControllerHud::WindWaker, 0).y == 65);
  assert(ControllerHud::Plate(ControllerHud::WindWaker, 3).x == 279);
  assert(ControllerHud::Plate(ControllerHud::WindWaker, 3).size == 21);
  assert(ControllerHud::Plate(ControllerHud::WindWaker, 9).size == 18);
  const auto sword = ControllerHud::WindItemQuarter(0, true);
  assert(sword.x == 1046 && sword.y == 276 && sword.size == 64);
  const auto shoulder = ControllerHud::WindItemQuarter(3, false);
  assert(shoulder.x == 1118 && shoulder.y == 122 && shoulder.size == 64);
  for (int slot = 0; slot < 4; ++slot) {
    const auto item = ControllerHud::WindItemQuarter(slot, false);
    const auto ammo = ControllerHud::WindAmmoQuarter(item, 6);
    assert(ammo.x + 44 == item.x + item.size + 8);
    assert(ammo.y + ammo.size == item.y + item.size + 4);
    assert(ammo.x < item.x + item.size && ammo.y < item.y + item.size);
  }
}
