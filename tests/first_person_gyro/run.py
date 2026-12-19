"""Exercise the production first-person pitch block and real stick smoothing."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
player = (root / "soh/src/overlays/actors/ovl_player_actor/z_player.c").read_text()
pitch = player.split("// First person without weapon", 1)[1].split("// X Axis", 1)[0]
lib = (root / "soh/src/code/z_lib.c").read_text()
start = lib.index("s16 Math_SmoothStepToS(")
smooth = lib[start:lib.index("\n}", start) + 2]
source = r"""
#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
typedef int16_t s16;
typedef int32_t s32;
typedef float f32;
#define CLAMP(x,lo,hi) ((x)<(lo)?(lo):(x)>(hi)?(hi):(x))
#define CVAR_SETTING(name) name
#define CVarGetInteger(name,unused) (!strcmp(name,"Controls.RightStickAim") ? 1 : disable)
#define GameInteractor_Should(...) true
@SMOOTH@
static int step(int angle, int left, int right, float gyro, int disable) {
    struct { struct { struct { struct { s16 x; } rot; } focus; } actor; } p, *this = &p;
    struct { struct { int stick_y, right_stick_y; } rel; struct { float gyro_x; } cur; }
        input = {{left, right}, {gyro}}, *sControlInput = &input;
    s16 temp2 = 0;
    int invertYAxisMulti = 1;
    float yAxisMulti = 1;
    p.actor.focus.rot.x = angle;
    @PITCH@
    return p.actor.focus.rot.x;
}
int main(void) {
    for (int disable = 0; disable <= 1; ++disable) {
        int pitch = 0;
        for (int i = 0; i < 10; ++i) pitch = step(pitch, 0, 0, -1, disable);
        assert(pitch == 7500);
        assert(step(0, 0, 0, 1, disable) == -750);
        assert(step(0, 0, 0, 0.01f, disable) == 0);
        assert(step(13900, 0, 0, -1, disable) == 14000);
        assert(step(-13900, 0, 0, 1, disable) == -14000);
        int stick = disable ? 336 : 240;
        assert(step(0, 14, 0, 0, disable) == stick);
        assert(step(0, 0, 14, 0, disable) == stick);
        assert(step(0, 14, 0, -1, disable) == stick + 750);
        assert(step(1400, 0, 0, 0, disable) == (disable ? 1400 : 1300));
    }
}
""".replace("@SMOOTH@", smooth).replace("@PITCH@", pitch)
with tempfile.TemporaryDirectory(dir=Path(__file__).parent) as tmp:
    binary = Path(tmp) / "pitch"
    subprocess.run(["cc", "-std=c11", "-x", "c", "-", "-o", binary, "-lm"],
                   input=source, text=True, check=True)
    subprocess.run([binary], check=True)
print("First-person gyro, stick, deadzone, auto-centering and pitch limits passed")
