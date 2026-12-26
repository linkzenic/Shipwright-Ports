#pragma once
#include <cstdint>

namespace DualScreenPolicy {
constexpr bool CanAssign(bool focused, bool sameScene, uint32_t ownedAndAllowed, uint32_t targets, int slot,
                         int button) {
    return focused && sameScene && slot >= 0 && slot < 24 && button >= 1 && button <= 7 &&
           (ownedAndAllowed & (1u << slot)) && (targets & (1u << (button - 1)));
}

// Move the replaced assignment to the old occurrence, just like the pause inventory.
template <typename Items, typename Slots, typename OnSwap>
void SwapDuplicate(int inventorySlot, int destination, Items& items, Slots& slots, OnSwap onSwap) {
    for (int i = 0; i < 7; ++i) {
        if (i != destination && slots[i] == inventorySlot) {
            items[i + 1] = items[destination + 1];
            slots[i] = slots[destination];
            onSwap(i + 1);
        }
    }
}
} // namespace DualScreenPolicy
