#pragma once
#include <mutex>

namespace TouchFreeLook {
struct Delta {
    float x = 0, y = 0;
};

inline bool UsesCamera(int style, bool gameCubeCamera) {
    return style != 2 || gameCubeCamera;
}

// UI events can arrive several times between game ticks. Never hold a swipe
// like a stick, and never let one leak into a different camera mode.
class Input {
  public:
    bool Move(float dx, float dy) {
        std::lock_guard lock(mutex);
        if (!enabled) return false;
        pending.x += dx;
        pending.y += dy;
        return true;
    }
    Delta Take(bool allow) {
        std::lock_guard lock(mutex);
        enabled = allow;
        Delta result = allow ? pending : Delta{};
        pending = {};
        return result;
    }
    void Clear() {
        std::lock_guard lock(mutex);
        pending = {};
    }
  private:
    std::mutex mutex;
    Delta pending;
    bool enabled = false;
};
inline Input input;
}
