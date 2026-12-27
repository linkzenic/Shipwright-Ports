#include "soh/soh/Enhancements/controls/TouchRightStick.h"
#include "soh/soh/Enhancements/controls/TouchFreeLook.h"
#include <cassert>
#include <initializer_list>
static void TestSwipe() {
    TouchFreeLook::Input swipe;
    // Disabled by default: right-stick and item routing remain available.
    assert(!swipe.Move(.5f, .5f));
    swipe.Take(true);
    assert(swipe.Move(.25f, -.5f));
    assert(swipe.Move(.5f, .25f));
    auto delta = swipe.Take(true);
    assert(delta.x == .75f && delta.y == -.25f);
    delta = swipe.Take(true);
    assert(delta.x == 0 && delta.y == 0); // A stationary finger never repeats the last drag.
    assert(swipe.Move(-.25f, 0));
    assert(swipe.Take(true).x == -.25f); // Reverse without crossing the original touch point.
    swipe.Move(1, 1);
    swipe.Clear();
    assert(swipe.Take(true).y == 0);
    swipe.Move(1, 1);
    assert(swipe.Take(false).x == 0); // Menu, cutscene or non-camera mode.
    assert(!swipe.Move(1, 1));
    assert(swipe.Take(true).x == 0);
    for (int style = 0; style <= 3; ++style) {
        assert(TouchFreeLook::UsesCamera(style, true));
        assert(TouchFreeLook::UsesCamera(style, false) == (style != 2));
    }
}

int main() {
    TestSwipe();
    for (int style = 0; style <= 3; ++style)
    for (bool playing : {false, true})
    for (bool notes : {false, true})
    for (bool camera : {false, true})
    for (bool gcCamera : {false, true}) {
        const auto r = TouchHud::RouteRightStick(style, playing, notes, camera, gcCamera, 85, -85);
        const bool owned = style == 1 || style == 2;
        const bool axes = owned && (playing ? style == 2 && notes : camera && (style == 1 || gcCamera));
        const bool buttons = style == 2 && !playing && !gcCamera;
        assert(r.x == (axes ? 85 : 0));
        assert(r.y == (axes ? -85 : 0));
        assert(r.buttons == (buttons ? 5u : 0u));
        assert(!(r.buttons && (r.x || r.y)));
    }
    assert(TouchHud::RouteRightStick(2, false, false, false, false, 42, -42).buttons == 0);
    assert(TouchHud::RouteRightStick(2, false, false, false, false, -85, 85).buttons == 10);
}
