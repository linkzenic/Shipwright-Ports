#pragma once

namespace AndroidAudioCadence {
constexpr int Normal = 1680;
constexpr int Extended = 3200;

// Use the longest presentation interval of the whole cadence, not just this tick.
// At 30/20 the renderer alternates one and two frames between audio submissions.
constexpr int Target(int renderFps, int tickHz) {
    if (renderFps <= 0 || tickHz <= 0) {
        return Normal;
    }
    const int longestTick = 1 + (renderFps - 1) / tickHz;
    return 20LL * longestTick > renderFps ? Extended : Normal;
}
}
