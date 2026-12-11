#include "soh/soh/Enhancements/controls/ControllerHudBindings.h"
#include <cassert>
#include <cstdint>
#include <initializer_list>

int main() {
  using namespace ControllerHud;
  assert(NaviRoute(0x100, true, true, false, false) == 0);
  assert(NaviRoute(0x100, true, false, false, false) == 8);
  assert(NaviRoute(0x100, true, true, true, false) == 8);
  assert(NaviRoute(0x100, true, true, false, true) == 0x100);
  assert(NaviRoute(0x100, false, true, false, false) == 0x100);
  assert(NaviRoute(0x108, true, true, false, false) == 8);
  assert(Shoulder(true, false) == 1);
  assert(Shoulder(true, true) == 0x10);
  assert(Shoulder(false, false) == 0x10);
  assert(Shoulder(false, true) == 1);
  for (uint32_t note : {0x8000u, 1u, 2u, 4u, 8u}) {
    assert(NaviShortcut(note, true, true, true, false) == note);
  }
  assert(NaviShortcut(0x010001C0, true, true, false, false) == 0x010000C8);
  assert(NaviShortcut(0x100, false, true, false, false) == 0x100);
  assert(NaviShortcut(0x100, true, false, false, false) == 0x100);
  assert(NaviShortcut(0x100, true, true, true, false) == 0x100);
  assert(NaviShortcut(0x100, true, true, false, true) == 0x100);
  assert(PreserveCustomButtons(0xFFFFFFFF) == 0xFFFF00C0);
  assert(PreserveCustomButtons(0x01000000) == 0x01000000);
}
