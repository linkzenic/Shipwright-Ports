"""Compile the production Apple gyro gain expressions with focused test inputs."""
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[2]
source = (root / 'libultraship/src/ship/controller/controldevice/controller/mapping/sdl/SDLGyroMapping.cpp').read_text()
start = source.index('        const float horizontal =')
end = source.index('\n#else', start)
body = source[start:end]
fixture = r'''
#include <algorithm>
#include <cassert>
#include <string>
#include <map>
struct Vars {
    std::map<std::string, int> values;
    int GetInteger(const char* key, int fallback) {
        auto it = values.find(key);
        return it == values.end() ? fallback : it->second;
    }
};
void apply(Vars* cvars, float& x, float& y) {
    const std::string gainKey = "P0.Controller";
    float gyroData[] = {3.0f, 4.0f, 0.0f};
    float mNeutralPitch = 1.0f, mNeutralYaw = 2.0f;
@BODY@
}
int main() {
    Vars v; float x, y;
    apply(&v, x, y); assert(x == 2.0f && y == 3.0f);
    v.values["P0.ControllerHorizontalSensitivity"] = 200;
    apply(&v, x, y); assert(x == 2.0f && y == 4.0f);
    v.values["P0.ControllerVerticalSensitivity"] = 50;
    apply(&v, x, y); assert(x == 1.0f && y == 4.0f);
    v.values["P0.ControllerVerticalSensitivity"] = -1;
    v.values["P0.ControllerHorizontalSensitivity"] = 999;
    apply(&v, x, y); assert(x == 0.0f && y == 6.0f);
}
'''.replace('@BODY@', body)
out = root / 'build/apple-gyro-tests'
out.mkdir(parents=True, exist_ok=True)
(out / 'test.cpp').write_text(fixture)
subprocess.run(['c++', '-std=c++17', str(out / 'test.cpp'), '-o', str(out / 'test')], check=True)
subprocess.run([str(out / 'test')], check=True)
print('PASS: 150/100 defaults, independent axes, calibration subtraction, saved overrides, 0–300 clamping.')
