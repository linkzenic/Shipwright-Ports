"""Exercise the production iOS face-button setter across layouts and transitions."""
import argparse,re,subprocess
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--scratch',type=Path,required=True);a=p.parse_args()
root=Path(__file__).resolve().parents[2];source=(root/'soh/ios/SOHiOSTouchControls.mm').read_text()
start=source.index('- (void)setSOHFaceButtonLayout:(NSInteger)layout {');opening=source.index('{',start);end=opening+1;depth=1
while depth:
    depth+=(source[end]=='{')-(source[end]=='}');end+=1
body=source[opening+1:end-1].replace('[self setNeedsLayout];','self.needsLayout = true;')
constants='\n'.join(re.findall(r'constexpr int kButton[ABXY] = \d+;',source));assert len(constants.splitlines())==4
# The virtual controller forwards b0..b3 as SDL A/B/X/Y, respectively.
assert '"a:b0,b:b1,x:b2,y:b3,back:b4,guide:b5,start:b6,"' in source
fixture=r'''
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
using NSInteger=long;
@CONSTANTS@
struct Button {int controllerButton=-1;};
struct Overlay {
    NSInteger faceButtonLayout=-1;
    bool needsLayout=false;
    Button buttonA,buttonB,buttonX,buttonY;
    void set(NSInteger layout) {auto& self=*this; @BODY@}
    std::array<int,4> pressedLetters() const {
        return {buttonA.controllerButton,buttonB.controllerButton,buttonX.controllerButton,buttonY.controllerButton};
    }
};
int main(){
    Overlay overlay;
    for(NSInteger previous : {-1L,0L,1L,2L,3L})for(NSInteger layout : {-1L,0L,1L,2L,3L}){
        overlay.set(previous);overlay.needsLayout=false;overlay.set(layout);
        assert(overlay.faceButtonLayout==std::clamp<NSInteger>(layout,0,2));
        assert(overlay.needsLayout);
        assert((overlay.pressedLetters()==std::array<int,4>{0,1,2,3}));
    }
    puts("PASS: iOS A/B/X/Y emit matching logical buttons in all three layouts and after every layout transition");
}
'''.replace('@CONSTANTS@',constants).replace('@BODY@',body)
a.scratch.mkdir(parents=True,exist_ok=True);cpp=a.scratch/'ios_face_buttons.cpp';exe=a.scratch/'ios_face_buttons';cpp.write_text(fixture)
subprocess.run(['c++','-std=c++17',str(cpp),'-o',str(exe)],check=True);subprocess.run([str(exe)],check=True)
