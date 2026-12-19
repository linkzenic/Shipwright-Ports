#include "soh/soh/Enhancements/controls/MobileGyro.h"
#include <cassert>

int main() {
    using namespace MobileGyro;
    const std::vector<Source> pads{{1, "one", "Controller"}, {2, "two", "Controller"}};
    assert(Resolve(pads, "two", -1)->instance == 2);
    assert(!Resolve(pads, "missing", 1));
    assert(!Resolve(pads, "", -1));
    assert(!Resolve({}, "one", -1));
    assert(Resolve({{3, "one", "Reconnected"}}, "one", 1)->instance == 3);
    const std::vector<Source> identical{{1, "same", "Controller"}, {2, "same", "Controller"}};
    assert(!Resolve(identical, "same", -1));
    assert(Resolve(identical, "same", 2)->instance == 2);
    assert(!Resolve({{1, "same", "Controller"}}, "same", 2, true));
    assert(!Resolve(identical, "same", -1, true));
    assert(Resolve({{1, "one", "Legacy"}}, "", -1)->instance == 1);
  assert(ResolveDefault(pads, {1,2})->instance == 1);
  assert(ResolveDefault(pads, {1,2}, 2)->instance == 2);
  assert(ResolveDefault(pads, {2})->instance == 2);
  assert(ResolveDefault(pads, {9}) == nullptr);
  assert(ResolveDefault(pads, {} ) == nullptr);
  const std::vector<Source> renamed{{3,"three","A controller"},{2,"two","Z controller"}};
  assert(ResolveDefault(renamed, {2,3})->instance == 2);
  // Explicit controller choices still resolve independently of the default port selection.
  assert(Resolve(pads,"two",-1)->instance == 2);
}
