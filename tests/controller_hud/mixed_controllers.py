"""Run production HUD and SDL mapping code against mixed controller inputs."""
import argparse, re, subprocess
from pathlib import Path
root=Path(__file__).resolve().parents[2]
p=argparse.ArgumentParser();p.add_argument('--scratch',type=Path,required=True);a=p.parse_args()
def extract(source, signature):
 start=source.index(signature);brace=source.index('{',start);end=brace+1;depth=1
 while depth:depth+=(source[end]=='{')-(source[end]=='}');end+=1
 return source[start:end]
hud=(root/'soh/soh/Enhancements/controls/ControllerHud.cpp').read_text()
functions=[extract(hud,'static bool MatchHudBindings()'),extract(hud,'extern "C" uint32_t ControllerHud_MapButtons(')]
functions.insert(0,extract(hud,"static bool JumpReplacesItem("))
for cls in ['SDLButtonToButtonMapping','SDLAxisDirectionToButtonMapping']:
 src=(root/f'libultraship/src/ship/controller/controldevice/controller/mapping/sdl/{cls}.cpp').read_text()
 for method in ['UpdatePad(','UpdatePadForDevice(']:functions.insert(0,extract(src,f'void {cls}::{method}'))
fixture=r'''
#define CVAR_PREFIX_SETTING "gSettings"
#define CVAR_PREFIX_ENHANCEMENT "gEnhancements"
#include "soh/cvar_prefixes.h"
#include "soh/Enhancements/controls/ControllerHudBindings.h"
#include "soh/Enhancements/controls/ControllerHudLayout.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#define SPDLOG_INFO(...) ((void)0)
using CONTROLLERBUTTONS_T=uint32_t;
enum SDL_GameControllerButton {SDL_CONTROLLER_BUTTON_A,SDL_CONTROLLER_BUTTON_B,SDL_CONTROLLER_BUTTON_X,SDL_CONTROLLER_BUTTON_Y,SDL_CONTROLLER_BUTTON_BACK,SDL_CONTROLLER_BUTTON_GUIDE,SDL_CONTROLLER_BUTTON_START,SDL_CONTROLLER_BUTTON_LEFTSTICK,SDL_CONTROLLER_BUTTON_RIGHTSTICK,SDL_CONTROLLER_BUTTON_LEFTSHOULDER,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,SDL_CONTROLLER_BUTTON_DPAD_UP,SDL_CONTROLLER_BUTTON_DPAD_DOWN,SDL_CONTROLLER_BUTTON_DPAD_LEFT,SDL_CONTROLLER_BUTTON_DPAD_RIGHT};
enum {SDL_CONTROLLER_AXIS_LEFTX,SDL_CONTROLLER_AXIS_LEFTY,SDL_CONTROLLER_AXIS_RIGHTX,SDL_CONTROLLER_AXIS_RIGHTY,SDL_CONTROLLER_AXIS_TRIGGERLEFT,SDL_CONTROLLER_AXIS_TRIGGERRIGHT};
constexpr int SDL_CONTROLLER_TYPE_VIRTUAL=99,SDL_JOYSTICK_AXIS_MAX=32767;
struct SDL_GameController {int type=0;bool full=true;std::array<bool,15> pressed{};std::array<int,6> axes{};};
int SDL_GameControllerGetType(SDL_GameController* p){return p->type;}
bool SDL_GameControllerHasAxis(SDL_GameController* p,int){return p->full;}
bool SDL_GameControllerHasButton(SDL_GameController* p,int b){return p->full||b==SDL_CONTROLLER_BUTTON_A;}
int SDL_GameControllerGetButton(SDL_GameController* p,int b){return p->pressed.at(b);}
int SDL_GameControllerGetAxis(SDL_GameController* p,int b){return p->axes.at(b);}
uint32_t SDL_GetTicks(){return 1;}
constexpr uint32_t BTN_A=0x8000,BTN_B=0x4000,BTN_Z=0x2000,BTN_START=0x1000,BTN_DUP=0x800,BTN_DDOWN=0x400,BTN_DLEFT=0x200,BTN_DRIGHT=0x100,BTN_L=0x20,BTN_R=0x10,BTN_CUP=8,BTN_CDOWN=4,BTN_CLEFT=2,BTN_CRIGHT=1;
std::map<std::string,int> vars;
int CVarGetInteger(const char* key,int fallback){auto i=vars.find(key);return i==vars.end()?fallback:i->second;}
void CVarSetInteger(const char* key,int v){vars[key]=v;}
const char *kPreset="preset",*kLabels="labels",*kWindLabels="windlabels";
int style=1;bool touch=false;int ItemStyle(){return style;}int TouchHud_IsActive(){return touch;}
std::array<bool,3> sArtworkReady{false,true,true};std::atomic<bool> sNaviRequest{false};std::atomic<uint32_t>sNaviRequestTime{0};bool sNaviRightHeld=false;
struct Play{struct{int state=0,debugState=0;}pauseCtx;struct{bool naviCalling=false;}interfaceCtx;uint32_t stateFlags2=0;};Play* gPlayState=nullptr;
#define GET_PLAYER(p) p
constexpr uint32_t PLAYER_STATE2_OCARINA_PLAYING=1;
namespace Ship {
enum {Keyboard,SDLGamepad};enum {NEGATIVE=-1,POSITIVE=1};
struct Mapping{uint32_t mBitmask;Mapping(uint32_t mask):mBitmask(mask){}virtual ~Mapping()=default;virtual void UpdatePad(uint32_t&)=0;virtual int GetPhysicalDeviceType(){return SDLGamepad;}};
struct SDLButtonToButtonMapping:Mapping{int mPortIndex=0,mControllerButton;SDLButtonToButtonMapping(uint32_t m,int b):Mapping(m),mControllerButton(b){}void UpdatePad(uint32_t&)override;void UpdatePadForDevice(uint32_t&,SDL_GameController*);};
struct SDLAxisDirectionToButtonMapping:Mapping{int mPortIndex=0,mControllerAxis,mAxisDirection;SDLAxisDirectionToButtonMapping(uint32_t m,int a,int d):Mapping(m),mControllerAxis(a),mAxisDirection(d){}bool AxisIsStick(){return mControllerAxis<4;}bool AxisIsTrigger(){return mControllerAxis>=4;}void UpdatePad(uint32_t&)override;void UpdatePadForDevice(uint32_t&,SDL_GameController*);};
struct KeyboardMapping:Mapping{bool pressed=false;KeyboardMapping(uint32_t m):Mapping(m){}int GetPhysicalDeviceType()override{return Keyboard;}void UpdatePad(uint32_t& p)override{if(pressed)p|=mBitmask;}};
struct Button{std::map<std::string,std::shared_ptr<Mapping>> mappings;auto& GetAllButtonMappings(){return mappings;}};
struct Controller{std::map<uint32_t,std::shared_ptr<Button>> buttons;auto& GetAllButtons(){return buttons;}};
struct Manager{std::unordered_map<int32_t,SDL_GameController*> pads;auto GetConnectedSDLGamepadsForPort(int){return pads;}};
struct DeviceSettings{int GetStickAxisThresholdPercentage(){return 25;}int GetTriggerAxisThresholdPercentage(){return 25;}};
struct Deck{Manager manager;Controller controller;DeviceSettings settings;bool blocked=false;bool GamepadGameInputBlocked(){return blocked;}Manager*GetConnectedPhysicalDeviceManager(){return &manager;}Controller*GetControllerByPort(int){return &controller;}DeviceSettings*GetGlobalSDLDeviceSettings(){return &settings;}};
struct Gui{int saves=0;void SaveConsoleVariablesNextFrame(){++saves;}};
struct Window{Gui gui;Gui*GetGui(){return &gui;}};
struct Context{Deck deck;Window window;static Context*GetRawInstance(){static Context c;return &c;}Deck*GetControlDeck(){return &deck;}Window*GetWindow(){return &window;}};
@SDL_FUNCTIONS@
}
@PROFILE@
constexpr uint32_t BTN_CUSTOM_JUMP=0x01000000;
uint32_t sJumpItems=0;
bool unbound=false;
bool ManualJump_NeedsBinding(){return unbound;}
@HUD_FUNCTIONS@
int main(){
 auto& deck=Ship::Context::GetRawInstance()->deck;
 SDL_GameController full,partial,virtualPad;partial.full=false;virtualPad.type=SDL_CONTROLLER_TYPE_VIRTUAL;
 deck.manager.pads={{1,&full},{2,&partial},{3,&virtualPad}};
 auto add=[&](auto m){auto& b=deck.controller.buttons[m->mBitmask];if(!b)b=std::make_shared<Ship::Button>();
 auto d=std::dynamic_pointer_cast<Ship::SDLButtonToButtonMapping>(m);
 b->mappings[d?"P0-B"+std::to_string(m->mBitmask)+"-SDLB"+std::to_string(d->mControllerButton):std::to_string(b->mappings.size())]=m;return m;};
 // Reproduce the TV configuration: D-down sends both C-down and D-down; X has no saved item binding.
 add(std::make_shared<Ship::SDLButtonToButtonMapping>(BTN_CDOWN,SDL_CONTROLLER_BUTTON_DPAD_DOWN));
 add(std::make_shared<Ship::SDLButtonToButtonMapping>(BTN_DDOWN,SDL_CONTROLLER_BUTTON_DPAD_DOWN));
 add(std::make_shared<Ship::SDLButtonToButtonMapping>(BTN_CLEFT,SDL_CONTROLLER_BUTTON_A));
 add(std::make_shared<Ship::SDLButtonToButtonMapping>(0x01000000,SDL_CONTROLLER_BUTTON_LEFTSHOULDER));
 add(std::make_shared<Ship::SDLButtonToButtonMapping>(0x40,SDL_CONTROLLER_BUTTON_LEFTSTICK));
 add(std::make_shared<Ship::SDLAxisDirectionToButtonMapping>(BTN_CUP,SDL_CONTROLLER_AXIS_RIGHTY,Ship::NEGATIVE));
 add(std::make_shared<Ship::SDLAxisDirectionToButtonMapping>(BTN_R,SDL_CONTROLLER_AXIS_TRIGGERLEFT,Ship::POSITIVE));
 auto keyboard=add(std::make_shared<Ship::KeyboardMapping>(BTN_Z));
 auto raw=[&](){uint32_t value=0;for(auto& [mask,b]:deck.controller.buttons)for(auto& [id,m]:b->mappings)m->UpdatePad(value);return value;};
 auto read=[&](){return ControllerHud_MapButtons(raw());};
 auto reset=[&](){for(auto&[id,p]:deck.manager.pads){p->pressed.fill(false);p->axes.fill(0);}keyboard->pressed=false;deck.blocked=false;touch=false;sArtworkReady={false,true,true};vars.clear();style=1;};
 for(int theme:{1,2}){
  reset();style=theme;
  full.pressed[SDL_CONTROLLER_BUTTON_X]=true;assert(read()==raw());assert(vars.find(kPreset)==vars.end());
  vars[kPreset]=0;assert(read()==raw());assert(vars[kPreset]==0);
  vars[kPreset]=1;assert(read()==BTN_CDOWN);assert(vars[kPreset]==1);
  full.pressed.fill(false);full.pressed[SDL_CONTROLLER_BUTTON_DPAD_DOWN]=true;assert(read()==BTN_DDOWN);
  partial.pressed[SDL_CONTROLLER_BUTTON_DPAD_DOWN]=true;assert(read()==(BTN_CDOWN|BTN_DDOWN));
  full.pressed.fill(false);assert(read()==(BTN_CDOWN|BTN_DDOWN)); // Remote retains its own bindings.
  partial.pressed.fill(false);virtualPad.pressed[SDL_CONTROLLER_BUTTON_DPAD_DOWN]=true;assert(read()==(BTN_CDOWN|BTN_DDOWN));
  virtualPad.pressed.fill(false);full.pressed[SDL_CONTROLLER_BUTTON_X]=true;partial.pressed[SDL_CONTROLLER_BUTTON_A]=true;assert(read()==(BTN_CDOWN|BTN_CLEFT));
  partial.pressed.fill(false);vars[theme==2?kWindLabels:kLabels]=1;assert(read()==BTN_CLEFT); // BAYX label X is on C-left.
  full.pressed.fill(false);full.pressed[SDL_CONTROLLER_BUTTON_A]=true;assert(read()==BTN_B);
  full.pressed.fill(false);full.pressed[SDL_CONTROLLER_BUTTON_RIGHTSHOULDER]=true;assert(read()==BTN_CRIGHT);
  full.pressed.fill(false);full.axes[SDL_CONTROLLER_AXIS_TRIGGERRIGHT]=20000;assert(read()==BTN_R);
  full.axes.fill(0);full.axes[SDL_CONTROLLER_AXIS_TRIGGERLEFT]=20000;assert(read()==BTN_Z); // Saved trigger->R must not leak back in.
  full.axes.fill(0);partial.axes[SDL_CONTROLLER_AXIS_TRIGGERLEFT]=20000;assert(read()==BTN_R); // Fallback trigger mapping survives.
  partial.axes.fill(0);full.axes[SDL_CONTROLLER_AXIS_RIGHTY]=-20000;assert(read()==BTN_CUP);
  full.axes.fill(0);full.pressed[SDL_CONTROLLER_BUTTON_LEFTSHOULDER]=true;full.pressed[SDL_CONTROLLER_BUTTON_LEFTSTICK]=true;keyboard->pressed=true;assert(read()==(BTN_L|0x01000000|0x40|BTN_Z));
  keyboard->pressed=false;full.pressed.fill(false);full.pressed[SDL_CONTROLLER_BUTTON_X]=true;deck.blocked=true;assert(read()==0);
  deck.blocked=false;vars[kPreset]=0;assert(read()==raw()); // Explicit opt-out after migration remains available.
  vars[kPreset]=1;vars[theme==2?kWindLabels:kLabels]=0;touch=true;sArtworkReady={false,false,false};assert(read()==BTN_CDOWN); // Modern touch + physical controller.
 }
 reset();vars[kPreset]=1;SDL_GameController second;deck.manager.pads[4]=&second;
 full.pressed[SDL_CONTROLLER_BUTTON_DPAD_DOWN]=true;second.pressed[SDL_CONTROLLER_BUTTON_X]=true;
 assert(read()==(BTN_DDOWN|BTN_CDOWN));
 deck.manager.pads.erase(2);assert(read()==(BTN_DDOWN|BTN_CDOWN));
 deck.manager.pads.erase(1);assert(read()==BTN_CDOWN);
 deck.manager.pads[1]=&full;assert(read()==(BTN_DDOWN|BTN_CDOWN));
 deck.manager.pads.erase(4);deck.manager.pads[2]=&partial;
 reset();style=0;full.pressed[SDL_CONTROLLER_BUTTON_DPAD_DOWN]=true;assert(read()==raw());
 Play game;gPlayState=&game;
 vars[CVAR_REMAKE_MODE]=1;
 vars[CVAR_REMAKE_VAULT]=0;
 vars[RemakeMode_TouchKey(3)]=3;
 assert(RemakeMode_VaultMode()==0 && RemakeMode_TouchChoice(3,2)==1 && RemakeMode_TouchChoice(2,2)==1);
 assert(RemakeMode_TouchChoice(1,2)==2);
 vars[CVAR_REMAKE_MODE]=0;
 assert(RemakeMode_VaultMode()==1 && RemakeMode_TouchChoice(3,2)==2);
 for(int theme:{1,2})for(int swap:{0,1}){
  reset();style=theme;vars[kPreset]=1;vars[theme==2?kWindLabels:kLabels]=swap;
  vars[CVAR_REMAKE_MODE]=1;
  full.pressed[SDL_CONTROLLER_BUTTON_X]=true;
  const auto item=swap?BTN_CLEFT:BTN_CDOWN;
  assert(read()==BTN_CUSTOM_JUMP && JumpReplacesItem(swap?1:2) && !JumpReplacesItem(swap?2:1));
  deck.blocked=true;assert(read()==0);deck.blocked=false;
  vars[CVAR_SETTING("DisableChanges")]=1;assert(read()==item);vars[CVAR_SETTING("DisableChanges")]=0;
  touch=true;assert(read()==BTN_CUSTOM_JUMP && !JumpReplacesItem(swap?1:2));touch=false;
  game.pauseCtx.state=1;assert(read()==item && !JumpReplacesItem(swap?1:2));game.pauseCtx.state=0;
  game.stateFlags2=1;assert(read()==item);game.stateFlags2=0;
  vars["gEnhancements.RemakeMode.JumpButton"]=2;assert(read()==BTN_CUSTOM_JUMP);
  full.pressed.fill(false);full.pressed[SDL_CONTROLLER_BUTTON_LEFTSHOULDER]=true;
  assert(read()==BTN_L);
  vars[CVAR_REMAKE_MODE]=0;assert(read()==(BTN_L|BTN_CUSTOM_JUMP));
 }
 reset();style=0;vars[CVAR_REMAKE_MODE]=1;
 add(std::make_shared<Ship::SDLButtonToButtonMapping>(BTN_CRIGHT,SDL_CONTROLLER_BUTTON_X));
 full.pressed[SDL_CONTROLLER_BUTTON_X]=true;assert(read()==BTN_CUSTOM_JUMP && JumpReplacesItem(3));
 keyboard->pressed=true;assert(read()==(BTN_CUSTOM_JUMP|BTN_Z));keyboard->pressed=false;
 vars[CVAR_REMAKE_JUMP]=0;assert(read()==BTN_CRIGHT);
 reset();style=0;vars[CVAR_REMAKE_MODE]=1;unbound=true;
 full.pressed[SDL_CONTROLLER_BUTTON_LEFTSTICK]=true;assert(read()==0x40);
 unbound=false;assert(read()==0x40);
 reset();deck.manager.pads.erase(1);partial.pressed[SDL_CONTROLLER_BUTTON_DPAD_DOWN]=true;assert(read()==raw());
}
'''
sdl='\n'.join(x for x in functions if x.startswith('void '));hudcode='\n'.join(x for x in functions if not x.startswith('void '));fixture=fixture.replace('@SDL_FUNCTIONS@',sdl).replace('@HUD_FUNCTIONS@',hudcode)
fixture=fixture.replace('@PROFILE@',re.sub(r'^#(?:include|pragma).*$', '', (root/'soh/soh/Enhancements/RemakeMode.h').read_text(), flags=re.M))
a.scratch.mkdir(parents=True,exist_ok=True);cpp=a.scratch/'mixed_controllers.cpp';exe=a.scratch/'mixed_controllers';cpp.write_text(fixture)
subprocess.run(['c++','-std=c++17','-I',str(root/'soh'),str(cpp),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
print('PASS: PR/WW per-device bindings, preserved preferences, ABXY/BAYX, partial/virtual controllers, triggers, sticks, custom jump/modifiers, keyboard, input capture, Modern touch and Original HUD')
