#pragma once
#include "soh/Enhancements/controls/TouchFreeLook.h"
#include <CoreGraphics/CoreGraphics.h>
#include <algorithm>

inline bool SOHTouchLookMove(CGPoint point, CGPoint& previous, CGSize screen) {
    const CGFloat edge = std::max<CGFloat>(1, std::min(screen.width, screen.height));
    const CGPoint delta = CGPointMake(point.x - previous.x, point.y - previous.y);
    previous = point;
    return TouchFreeLook::input.Move(delta.x / edge, delta.y / edge);
}
