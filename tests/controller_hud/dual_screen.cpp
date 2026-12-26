#include "soh/soh/Enhancements/controls/DualScreenPolicy.h"
#include <array>
#include <cassert>

int main() {
  using namespace DualScreenPolicy;
  assert(CanAssign(true, true, 1u << 23, 1u << 6, 23, 7));
  assert(!CanAssign(false, true, 1, 1, 0, 1));
  assert(!CanAssign(true, false, 1, 1, 0, 1));
  assert(!CanAssign(true, true, 0, 1, 0, 1)); // absent/age-restricted item
  assert(!CanAssign(true, true, 1, 0, 0, 1)); // reserved theme shortcut
  for (int slot : {-100, -1, 24, 100})
    assert(!CanAssign(true, true, ~0u, ~0u, slot, 1));
  for (int button : {-1, 0, 8, 100})
    assert(!CanAssign(true, true, ~0u, ~0u, 0, button));
  std::array<int, 8> items = {99, 10, 20, 30, 40, 50, 60, 70};
  std::array<int, 7> slots = {0, 1, 2, 3, 4, 5, 6};
  int swapped = 0;
  SwapDuplicate(1, 5, items, slots, [&](int button) { swapped = button; });
  assert(swapped == 2 && items[2] == 60 && slots[1] == 5);
  assert(items[0] == 99 && items[6] == 60 &&
         slots[5] == 5); // caller commits destination
  assert(items[1] == 10 && items[3] == 30 && items[7] == 70);
  items[6] = 255;
  slots[5] = 255;
  SwapDuplicate(0, 5, items, slots, [](int) {});
  assert(items[1] == 255 &&
         slots[0] == 255); // assigning to an empty button clears old occurrence
}
