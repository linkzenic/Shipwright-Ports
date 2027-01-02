#include <initializer_list>
#include "soh/soh/AndroidAudioCadence.h"

using namespace AndroidAudioCadence;
static_assert(Target(20, 20) == 1680);
static_assert(Target(30, 20) == 3200);
static_assert(Target(30, 30) == 1680); // Pause menu, no alternating frames.
static_assert(Target(60, 20) == 1680);
static_assert(Target(60, 30) == 1680);
static_assert(Target(0, 0) == Normal);

int main() {
    // Compare with the renderer's frame accumulator over one second.
    for (int hz : { 20, 30, 60 }) {
        for (int fps = hz; fps <= 240; ++fps) {
            int remainder = 0;
            bool longGap = false;
            for (int tick = 0; tick < hz; ++tick) {
                remainder += fps;
                int frames = 0;
                while (remainder >= hz) {
                    remainder -= hz;
                    ++frames;
                }
                longGap |= frames * 1000 > 50 * fps;
            }
            if (Target(fps, hz) != (longGap ? Extended : Normal)) return 1;
        }
    }
}
