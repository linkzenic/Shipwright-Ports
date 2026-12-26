"""Exercise production framebuffer/viewport math with a headless rendering backend."""
import argparse
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser()
parser.add_argument('--scratch', type=Path, required=True)
args = parser.parse_args()
args.scratch.mkdir(parents=True, exist_ok=True)
source = (root / 'libultraship/src/fast/interpreter.cpp').read_text()
header = (root / 'libultraship/include/fast/interpreter.h').read_text()


def block(text, start):
    begin = text.index(start)
    brace = text.index('{', begin)
    depth = 1
    end = brace + 1
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    return text[begin:end]


types = '\n'.join(block(header, 'struct ' + name) + ';' for name in ['XYWidthHeight', 'GfxDimensions', 'FBInfo'])
macros = source[source.index('#define HALF_SCREEN_WIDTH'):source.index('#define TEXTURE_CACHE_MAX_SIZE')]
methods = '\n'.join(block(source, name) for name in [
    'float Interpreter::AdjXForAspectRatio',
    'void Interpreter::AdjustWidthHeightForScale',
    'void Interpreter::AdjustVIewportOrScissor',
    'void Interpreter::CalcAndSetViewport',
    'void Interpreter::GfxDpSetScissor',
    'int Interpreter::CreateFrameBuffer',
    'int Interpreter::CreateFixedScaledFrameBuffer',
])
resize = block(source[source.index('void Interpreter::StartFrame()'):], 'for (auto& fb : mFrameBuffers)')
harness = r'''
#include <cassert>
#include <cmath>
#include <cstdint>
#include <map>
struct GfxClipParameters { bool depth; bool invertY; };
struct F3DVp_t { int16_t vscale[4], vtrans[4]; };
struct Backend {
    int next = 1;
    int CreateFramebuffer() { return next++; }
    GfxClipParameters GetClipParameters() { return {false, false}; }
    void UpdateFramebufferParameters(int, uint32_t, uint32_t, uint32_t, bool, bool, bool, bool) {}
};
TYPES
MACROS
class Interpreter {
public:
    std::map<int, FBInfo> mFrameBuffers;
    std::map<int, FBInfo>::iterator mActiveFrameBuffer = mFrameBuffers.end();
    bool mFbActive = false, mRendersToFb = true;
    int mMsaaLevel = 1;
    GfxDimensions mCurDimensions{}, mNativeDimensions{}, mGfxCurrentWindowDimensions{};
    XYWidthHeight mGameWindowViewport{};
    struct Rdp { XYWidthHeight viewport{}, scissor{}; bool viewport_or_scissor_changed = false; } state;
    Rdp* mRdp = &state;
    Backend backend;
    Backend* mRapi = &backend;
    float AdjXForAspectRatio(float) const;
    void AdjustWidthHeightForScale(uint32_t&, uint32_t&, uint32_t, uint32_t) const;
    void AdjustVIewportOrScissor(XYWidthHeight*);
    void CalcAndSetViewport(const F3DVp_t*);
    void GfxDpSetScissor(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
    int CreateFrameBuffer(uint32_t, uint32_t, uint32_t, uint32_t, uint8_t, bool);
    int CreateFixedScaledFrameBuffer(uint32_t, uint32_t, uint32_t, uint32_t);
    void Resize() { RESIZE }
};
METHODS
int main() {
    Interpreter renderer;
    renderer.mCurDimensions.width = 1920; renderer.mCurDimensions.height = 1080;
    renderer.mNativeDimensions.width = 320; renderer.mNativeDimensions.height = 240;
    const int dynamic = renderer.CreateFrameBuffer(320, 240, 320, 240, true, false);
    const int fixed = renderer.CreateFixedScaledFrameBuffer(1280, 960, 320, 240);
    const int legacy = renderer.CreateFrameBuffer(96, 112, 96, 112, false, true);
    assert(renderer.mFrameBuffers[fixed].orig_width == 320);
    assert(renderer.mFrameBuffers[fixed].applied_width == 1280);
    F3DVp_t viewport{{640, 480, 511, 0}, {640, 480, 511, 0}};
    renderer.mFbActive = true;
    renderer.mActiveFrameBuffer = renderer.mFrameBuffers.find(fixed);
    renderer.CalcAndSetViewport(&viewport);
    renderer.GfxDpSetScissor(0, 0, 0, 1280, 960);
    assert(renderer.state.viewport.width == 1280 && renderer.state.viewport.height == 960);
    assert(renderer.state.scissor.width == 1280 && renderer.state.scissor.height == 960);
    assert(renderer.state.scissor.x == 0 && renderer.state.scissor.y == 0);
    assert(renderer.AdjXForAspectRatio(100) == 100);
    renderer.mCurDimensions.width = 3840; renderer.mCurDimensions.height = 2160;
    renderer.Resize();
    assert(renderer.mFrameBuffers[fixed].applied_width == 1280);
    assert(renderer.mFrameBuffers[fixed].applied_height == 960);
    assert(renderer.mFrameBuffers[dynamic].applied_width == 3840);
    assert(renderer.mFrameBuffers[dynamic].applied_height == 2160);
    assert(renderer.mFrameBuffers[legacy].applied_width == 96);
    renderer.mFbActive = false;
    renderer.CalcAndSetViewport(&viewport);
    renderer.GfxDpSetScissor(0, 0, 0, 1280, 960);
    assert(renderer.state.viewport.width == 3840 && renderer.state.viewport.height == 2160);
    assert(renderer.state.scissor.width == 3840 && renderer.state.scissor.height == 2160);
    assert(renderer.state.scissor.x == 0 && renderer.state.scissor.y == 0);
}
'''
for key, value in [('TYPES', types), ('MACROS', macros), ('RESIZE', resize), ('METHODS', methods)]:
    harness = harness.replace(key, value)
path = args.scratch / 'renderer.cpp'
path.write_text(harness)
binary = args.scratch / 'renderer-check'
subprocess.run(['c++', '-std=c++17', '-Wall', '-Werror', str(path), '-o', str(binary)], check=True)
subprocess.run([str(binary)], check=True)
print('PASS: HD logical viewport, main-screen restoration, fixed/dynamic resize behavior')
