#include "soh/soh/Enhancements/controls/ControllerHudLayout.h"
#include "soh/soh/Enhancements/controls/QuickSelectArt.h"
#include "soh/soh/Enhancements/controls/QuickSelect.h"
#include <cassert>
#include <initializer_list>

int main() {
  assert(QS_CENTER_Y == 113 && QuickSelect_Pitch(320) < QuickSelect_Pitch(426));
  assert(QuickSelect_Scale(QS_TILE, 100) == 32);
  for (int scale = QS_MIN_SIZE; scale <= QS_MAX_SIZE; ++scale) {
    assert(QS_CENTER_Y + QuickSelect_Scale(84, scale) < 240);
    assert(QS_CENTER_Y - QuickSelect_Scale(67, scale) > 0);
    for (int width : {320, 426, 520}) {
      const int pitch = QuickSelect_Scale(QuickSelect_Pitch(width), scale);
      assert(pitch > QuickSelect_Scale(35, scale));
      assert(QuickSelect_Scale(31, scale) <= QuickSelect_Scale(QS_TILE, scale));
    }
  }
  for (int color = 0; color < QuickSelectArt::paletteCount; ++color) {
    const auto normal = QuickSelectArt::Sample(0,0,-3,color);
    const auto corner = QuickSelectArt::Sample(0,12,12,color);
    assert(normal.r > corner.r && normal.g > corner.g && normal.b > corner.b);
    const auto equipped = QuickSelectArt::Sample(1,12,12,color);
    assert(equipped.r == QuickSelectArt::Sample(1,12,12,0).r);
    assert(equipped.r < 130 && equipped.g < 80 && equipped.a == 252);
    assert(QuickSelectArt::Sample(2,15,0,color).r == 255);
  }
  for (int count = 2; count <= 19; ++count) {
    for (int cursor = 0; cursor < count; ++cursor) {
      bool seen[19] = {};
      assert(QuickSelect_Index(cursor, 0, count) == cursor);
      for (int i = -std::min(4, (count - 1)/2); i <= std::min(4, count/2); ++i) {
        int index = QuickSelect_Index(cursor, i, count);
        assert(index >= 0 && index < count && !seen[index]);
        seen[index] = true;
      }
    }
  }
  assert(QuickSelectArt::Sample(2,0,0).a == 0);
  assert(QuickSelectArt::Sample(2,15,0).a == 255);
  assert(QuickSelectArt::Sample(1,0,0).r > QuickSelectArt::Sample(0,0,0).r);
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
        assert(item.x == 283 && item.y == 18 && item.size == 13);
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
    {263,49,14}, {251,37,14}, {263,25,14}, {283,24,16}, {31,43,14},
    {31,69,14}, {18,56,14}, {44,56,14}, {239,12,18}, {275,37,14}
  };
  for (int slot = 0; slot < 10; ++slot) {
    const auto actual = ControllerHud::Plate(ControllerHud::Restoration, slot);
    assert(actual.x == restoration[slot].x && actual.y == restoration[slot].y && actual.size == restoration[slot].size);
  }
  for (int slot : {0, 1, 2, 3}) {
    const auto item = ControllerHud::Item(ControllerHud::Restoration, slot);
    assert(item.size == (slot == 3 ? 13 : 14));
    const auto ammo = ControllerHud::RestorationAmmo(item, 5);
    assert(ammo.x + 9 == item.x + item.size + 2 && ammo.y + 5 == item.y + item.size + 1);
  }
  static_assert(ControllerHud::PlateHeight(ControllerHud::Restoration, 3, 16) == 7);
  static_assert(ControllerHud::PlateHeight(ControllerHud::WindWaker, 3, 21) == 21);
  assert(ControllerHud::Plate(ControllerHud::Restoration, 3, true).x == 284);
  assert(ControllerHud::Plate(ControllerHud::Restoration, 2, true).y == 24);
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
