#include "TouchHud.h"
#include "DualScreen.h"
#include "soh/Enhancements/RemakeMode.h"
#if defined(__ANDROID__) || (defined(__IOS__) && !defined(__TVOS__))
#include "TouchHudGeometry.h"
#include "soh/SohGui/MobileMenuPreference.h"
#include "TouchHudBindings.h"
#include "TouchOcarina.h"
#include "TouchRightStick.h"
#include "TouchFreeLook.h"
#include "soh/ShipInit.hpp"
#include "soh/OTRGlobals.h"
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include <ship/Context.h>
#include <libultraship/bridge/consolevariablebridge.h>
#include <ship/window/Window.h>
#include <ship/window/gui/Gui.h>
#ifdef __ANDROID__
#include <jni.h>
#endif
#include <fast/Fast3dGui.h>
#include <fast/resource/type/Texture.h>
#include <ship/resource/ResourceManager.h>
#include "soh/ResourceManagerHelpers.h"
#include <vector>
#include <atomic>
#include <array>
#include <mutex>
extern "C" {
#include "functions.h"
#include "macros.h"
#include "variables.h"
extern PlayState* gPlayState;
int16_t OTRGetRectDimensionFromLeftEdge(float value);
int16_t OTRGetRectDimensionFromRightEdge(float value);
}
namespace {
std::atomic<bool> active{false};
std::atomic<bool> regularHudVisible{false};
std::atomic<bool> naviUtilityIcon{false};
std::atomic<int> state{0}; // low bits: menu/play/Navi-on-L/jump/free-look; bits 8..17: drawn content
std::atomic<uint32_t> drawnContent{0};
std::atomic<uint32_t> held{0}, pending{0};
std::atomic<bool> pendingMap{false}, mapPressed{false};
std::atomic<bool> pendingNavi{false}, naviPressed{false};
std::atomic<int> stickX{0}, stickY{0};
std::atomic<int> rightX{0}, rightY{0};
std::mutex layoutMutex;
std::array<TouchHud::Anchor, 10> anchors;
struct WindowIcon {
    std::string path;
    TouchHud::Anchor anchor;
    int alpha, color;
    float width, height, dx, dy;
};
std::vector<WindowIcon> pendingIcons, windowIcons;
float walletX = .84f, walletY = .945f;
#ifdef __ANDROID__
// UI thread writes stick state. The active menu slider reads it on the render thread.
std::atomic<int> menuDirection{0};
#endif
bool freeLookVisited = false;
void Reset() { held = pending = 0; pendingMap = mapPressed = pendingNavi = naviPressed = false; stickX = stickY = rightX = rightY = 0; }
bool AcceptsTouchInput() {
#if defined(__IOS__) && !defined(__TVOS__)
    // The Duo dashboard draws the inventory HUD while the upper touch controls still steer Link.
    return active && !regularHudVisible && !(state.load() & 1);
#else
    return TouchHud_IsActive();
#endif
}
bool ManualJumpActive() {
    return RemakeMode_ManualJump() &&
           !CVarGetInteger(CVAR_SETTING("DisableChanges"), 0);
}
bool OcarinaPlaying() {
    return gPlayState && GET_PLAYER(gPlayState) &&
           (GET_PLAYER(gPlayState)->stateFlags2 & PLAYER_STATE2_OCARINA_PLAYING);
}
void Init() {
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnGameFrameUpdate>([] {
        // This hook runs after Interface_Draw. Keep its completed list for interpolated frames.
        windowIcons.swap(pendingIcons);
        pendingIcons.clear();
        const auto context = Ship::Context::GetRawInstance();
        const bool menu = context && context->GetWindow() && context->GetWindow()->GetGui() &&
                          context->GetWindow()->GetGui()->GetMenuOrMenubarVisible();
        // Publish the completed frame's actual draws, not save-file assignments.
        // Hidden HUDs and title screens must retain full-sized button letters.
        int next = (menu ? 1 : 0) | (gPlayState != nullptr ? 2 : 0) |
                   (CVarGetInteger(CVAR_ENHANCEMENT("NaviOnL"), 0) ? 4 : 0) |
                   (ManualJumpActive() ? 8 : 0) |
                   (RemakeMode_FreeLook() ? 16 : 0) |
                   (CVarGetInteger(CVAR_CHEAT("MoonJumpOnL"), 0) ? 32 : 0) |
                   (gPlayState && gPlayState->pauseCtx.state != 0 ? 64 : 0) |
                   (OcarinaPlaying() ? 128 : 0);
#if defined(__ANDROID__) || (defined(__IOS__) && !defined(__TVOS__))
        // The Mobile Touch Menu supplies its own close button and occupies the overlay's utility row.
        if (menu && context->GetWindow()->GetGui()->GetMenu() && context->GetWindow()->GetGui()->GetMenu()->IsVisible() &&
            MobileMenuPreference::Enabled()) next |= 1 << 18;
#endif
        const auto content = drawnContent.exchange(0);
        if (!menu && active && gPlayState != nullptr) next |= content << 8;
        state = next;
        // A cutscene, item camera or paused game can skip the free-look path entirely.
        if (!freeLookVisited || menu) TouchFreeLook::input.Take(false);
        freeLookVisited = false;
        if (menu) Reset();
    });
}
RegisterShipInitFunc init(Init);
}
// Native overlays span the window, even when the game viewport is pillarboxed.
// The game thread builds one list per tick; every interpolated frame reuses it.
extern "C" int TouchHud_WindowIcon(int slot, const void* texture, int alpha, int color,
                                    float width, float height, float dx, float dy) {
    if (!TouchHud_IsActive() || slot < 0 || slot >= 10 || !texture ||
        (!CVarGetInteger(CVAR_PREFIX_ADVANCED_RESOLUTION ".Enabled", 0) && !CVarGetInteger(CVAR_LOW_RES_MODE, 0)) ||
        !ResourceMgr_OTRSigCheck((char*)texture)) return 0;
    std::lock_guard lock(layoutMutex);
    if (!TouchHud::Valid(anchors[slot])) return 0;
    if (alpha > 0)
        pendingIcons.push_back({static_cast<const char*>(texture), anchors[slot], alpha, color, width, height, dx, dy});
    return 1;
}

#if defined(__IOS__) && !defined(__TVOS__)
extern "C" bool SOHDuoUsesSplitViewport();
#endif
extern "C" void TouchHud_DrawWindowIcons() {
    if (windowIcons.empty() || !TouchHud_IsActive()) return;
    auto* context = Ship::Context::GetRawInstance();
    auto gui = std::dynamic_pointer_cast<Fast::Fast3dGui>(context->GetWindow()->GetGui());
    if (!gui) return;
    auto* vp = ImGui::GetMainViewport();
    auto* list = ImGui::GetForegroundDrawList(vp);
    float height = vp->Size.y;
#if defined(__IOS__) && !defined(__TVOS__)
    if (SOHDuoUsesSplitViewport()) height = std::floor(height / 2);
#endif
    for (const auto& icon : windowIcons) {
        if (!gui->HasTextureByName(icon.path)) {
            auto res = context->GetResourceManager()->LoadResource(icon.path, false);
            auto tex = std::dynamic_pointer_cast<Fast::Texture>(res);
            if (!tex) continue;
            gui->LoadGuiTexture(icon.path, *tex, "", ImVec4(1, 1, 1, 1));
        }
        const auto rect = TouchHud::ProjectWindow(icon.anchor, vp->Size.x, height, icon.width, icon.height,
                                                  icon.dx, icon.dy);
        list->AddImage(gui->GetTextureByName(icon.path), { vp->Pos.x + rect.left, vp->Pos.y + rect.top },
                       { vp->Pos.x + rect.right, vp->Pos.y + rect.bottom }, { 0, 0 }, { 1, 1 },
                       IM_COL32(icon.color >> 16, (icon.color >> 8) & 255, icon.color & 255, icon.alpha));
    }
}

extern "C" void TouchHud_TakeSwipe(float* x, float* y) {
    freeLookVisited = true;
    const bool allow = CVarGetInteger(CVAR_SETTING("TouchControls.FreeLookMode"), 0) == 1 &&
        TouchFreeLook::UsesCamera(TouchHud_GetStyle(), CVarGetInteger(CVAR_SETTING("TouchControls.GameCubeStickCamera"), 0)) &&
        !(state.load() & 1) && gPlayState && GET_PLAYER(gPlayState) && !gPlayState->pauseCtx.state &&
        !gPlayState->msgCtx.msgMode && !OcarinaPlaying() && !Player_InCsMode(gPlayState);
    auto swipe = TouchFreeLook::input.Take(allow);
    // One short screen edge of travel equals half a turn at default sensitivity.
    *x = swipe.x * 32768.0f;
    *y = swipe.y * 32768.0f;
}
extern "C" int TouchHud_GetStyle() {
    return CVarGetInteger(CVAR_SETTING("TouchControls.Style"), TouchHud::DefaultStyle);
}
extern "C" int TouchHud_GetState() { return state; }
extern "C" int TouchHud_GetBindings(int style, int32_t* bindings, int count) {
    if (!bindings || count != TouchHud::BindingCount) return 0;
    style = std::clamp<int>(style, 0, 3);
    const auto context = Ship::Context::GetRawInstance();
    const bool settingsReady = context && context->GetConsoleVariables();
    for (int i=0; i<TouchHud::BindingCount; ++i) {
        int action = settingsReady ? CVarGetInteger(TouchHud::BindingCvar(style, i), TouchHud::DefaultAction(style, i))
                                   : TouchHud::DefaultAction(style, i);
        bindings[i] = action >= 0 && action < TouchHud::ActionCount ? action : TouchHud::DefaultAction(style, i);
    }
    if (settingsReady && ManualJumpActive() && !OcarinaPlaying() && !(gPlayState && gPlayState->pauseCtx.state != 0)) {
        int choice = RemakeMode_TouchChoice(style, CVarGetInteger(TouchHud::JumpCvar(style), 0));
        int index = TouchHud::JumpIndex(style, choice);
        TouchHud::ApplyJump(style, index, bindings);
    }
    return TouchHud::BindingCount;
}
extern "C" void TouchHud_SetButton(uint32_t mask, int down) {
    // A semantic map action must not send N64 L: that may also answer Navi.
    if (mask == 0x10000) { if (down) pendingMap = true; return; }
    if (mask == 0x20000) {
        if (down && !(state.load() & 128)) pendingNavi = true;
        mask = 8; // Preserve the Fairy icon, but retain normal C-up look/note behavior.
    }
    if (down) { held.fetch_or(mask); pending.fetch_or(mask); }
    else held.fetch_and(~static_cast<uint32_t>(mask));
}
extern "C" void TouchHud_SetStick(int x, int y) {
    stickX = std::clamp(x, -85, 85); stickY = std::clamp(y, -85, 85);
}
extern "C" int TouchHud_SetRightStick(int x, int y) {
    int style = TouchHud_GetStyle();
    if (style != 1 && style != 2) { rightX = rightY = 0; return 0; }
    rightX = std::clamp(x, -85, 85); rightY = std::clamp(y, -85, 85);
    return 1;
}
extern "C" uint32_t TouchHud_RightStick(int8_t* x, int8_t* y) {
    if (!AcceptsTouchInput()) return 0;
    int style = TouchHud_GetStyle();
    if (style != 1 && style != 2) return 0;
    const auto result = TouchHud::RouteRightStick(style, (state.load() & 128) != 0,
        CVarGetInteger(CVAR_SETTING("CustomOcarina.RightStick"), 0),
        RemakeMode_FreeLook(),
        CVarGetInteger(CVAR_SETTING("TouchControls.GameCubeStickCamera"), 0), rightX.load(), rightY.load());
    // An idle touch stick must not erase a connected controller's input.
    if (result.x != 0 || result.y != 0) { *x = result.x; *y = result.y; }
    return result.buttons;
}
extern "C" void TouchHud_Reset() { TouchFreeLook::input.Clear(); Reset(); active = false; }
extern "C" void TouchHud_SetLayout(const float* values, int count, int visible, int useNaviIcon) {
    if (!visible) { active = false; return; }
    if (values == nullptr || count != 32) { active = false; return; }
    std::lock_guard lock(layoutMutex);
    for (int i = 0; i < 10; ++i) anchors[i] = {values[i*3], values[i*3+1], values[i*3+2]};
    walletX = values[30];
    walletY = values[31];
    naviUtilityIcon = useNaviIcon;
    active = true;
}
extern "C" void TouchHud_SetRegularHudVisible(int visible) {
    if (regularHudVisible.exchange(visible != 0) != (visible != 0)) Reset();
}
#ifdef __ANDROID__
extern "C" int TouchHud_MenuStickDirection() {
    return menuDirection.load();
}
extern "C" JNIEXPORT void JNICALL Java_com_dishii_soh_MainActivity_nativeMenuStick(JNIEnv*, jobject, jfloat x, jfloat rightX) {
    const float axis = std::abs(x) >= std::abs(rightX) ? x : rightX;
    menuDirection = axis > 0.45f ? 1 : axis < -0.45f ? -1 : 0;
}
extern "C" JNIEXPORT void JNICALL Java_com_dishii_soh_MainActivity_setRegularHudVisible(JNIEnv*, jobject, jboolean visible) {
    TouchHud_SetRegularHudVisible(visible);
}
extern "C" JNIEXPORT jboolean JNICALL Java_com_dishii_soh_MainActivity_touchLookDelta(JNIEnv*, jobject, jfloat x, jfloat y) {
    return TouchFreeLook::input.Move(x, y);
}
extern "C" JNIEXPORT void JNICALL Java_com_dishii_soh_MainActivity_cancelLookDelta(JNIEnv*, jobject) {
    TouchFreeLook::input.Clear();
}
extern "C" JNIEXPORT jboolean JNICALL Java_com_dishii_soh_MainActivity_integratedRightStick(JNIEnv*, jobject, jint x, jint y) {
    return TouchHud_SetRightStick(x, y);
}
extern "C" JNIEXPORT jint JNICALL Java_com_dishii_soh_MainActivity_integratedTouchState(JNIEnv*, jobject) {
    return TouchHud_GetState();
}
extern "C" JNIEXPORT jintArray JNICALL Java_com_dishii_soh_MainActivity_integratedTouchBindings(JNIEnv* env, jobject, jint style) {
    std::array<int32_t, TouchHud::BindingCount> bindings;
    TouchHud_GetBindings(style, bindings.data(), bindings.size());
    const auto result = env->NewIntArray(bindings.size());
    if (result) env->SetIntArrayRegion(result, 0, bindings.size(), bindings.data());
    return result;
}
extern "C" JNIEXPORT void JNICALL Java_com_dishii_soh_MainActivity_integratedTouchButton(JNIEnv*, jobject, jint mask, jboolean down) {
    TouchHud_SetButton(static_cast<uint32_t>(mask), down);
}
extern "C" JNIEXPORT void JNICALL Java_com_dishii_soh_MainActivity_integratedTouchStick(JNIEnv*, jobject, jint x, jint y) {
    TouchHud_SetStick(x, y);
}
extern "C" JNIEXPORT void JNICALL Java_com_dishii_soh_MainActivity_integratedTouchReset(JNIEnv*, jobject) { TouchHud_Reset(); }
extern "C" JNIEXPORT void JNICALL Java_com_dishii_soh_MainActivity_integratedTouchLayout(JNIEnv* env, jobject, jfloatArray values, jboolean visible, jboolean useNaviIcon) {
    if (!visible || !values || env->GetArrayLength(values) != 32) {
        TouchHud_SetLayout(nullptr, 0, false, false);
        return;
    }
    std::array<float, 32> data;
    env->GetFloatArrayRegion(values, 0, data.size(), data.data());
    if (env->ExceptionCheck()) { TouchHud_SetLayout(nullptr, 0, false, false); return; }
    TouchHud_SetLayout(data.data(), data.size(), visible, useNaviIcon);
}
#endif
extern "C" int TouchHud_SwapCorners() {
    if (!CVarGetInteger(CVAR_SETTING("TouchControls.SwapMinimapAndRupees"), 0) ||
        TouchHud_RegularHudVisible() || CVarGetInteger(CVAR_SETTING("TouchControls.Disabled"), 0))
        return false;
    const bool classic = TouchHud_GetStyle() == 0;
    return classic ? !(state.load() & 1) : TouchHud_IsActive();
}

extern "C" void TouchHud_WalletOrigin(int16_t* x, int16_t* y) {
    const bool classic = TouchHud_GetStyle() == 0;
    const int left = OTRGetRectDimensionFromLeftEdge(0);
    const int width = OTRGetRectDimensionFromRightEdge(SCREEN_WIDTH) - left;
    std::lock_guard lock(layoutMutex);
    // Fit the icon and up to three digits between Map and the right edge, below the face buttons.
    const float cx = classic || walletX <= 0 ? .84f : walletX;
    const float cy = classic || walletY <= 0 ? .945f : walletY;
    *x = left + std::clamp(int(cx * width) - 20, 0, std::max(0, width - 40));
    *y = std::clamp(int(cy * SCREEN_HEIGHT) - 8, 16, SCREEN_HEIGHT - 18);
}

extern "C" int16_t TouchHud_MinimapShift(int16_t originalX) {
    // Translate every layer by the same distance, including mirrored marks and compass arrows.
    return OTRGetRectDimensionFromLeftEdge(12) - OTRGetRectDimensionFromRightEdge(originalX);
}

extern "C" int TouchHud_NaviUtilityIcon() { return TouchHud_IsActive() && naviUtilityIcon; }
extern "C" int TouchHud_RegularHudVisible() {
    return regularHudVisible || DualScreen_UsingBottom();
}
extern "C" int TouchHud_IsActive() { return active && !TouchHud_RegularHudVisible() && !(state.load() & 1); }
extern "C" void TouchHud_MarkContent(int slot) {
    if (TouchHud_IsActive() && slot >= 0 && slot < 10) drawnContent.fetch_or(1u << slot);
}
extern "C" int TouchHud_ItemHidden(int slot) {
    if (!TouchHud_IsActive() || slot < 0 || slot >= 10) return false;
    std::lock_guard lock(layoutMutex);
    return anchors[slot].size == 0;
}
extern "C" int TouchHud_ItemRect(int slot, int16_t* x, int16_t* y, int16_t* size) {
    if (!TouchHud_IsActive() || slot < 0 || slot >= 10) return false;
    std::lock_guard lock(layoutMutex);
    if (!TouchHud::Valid(anchors[slot])) return false;
    const auto rect = TouchHud::Project(anchors[slot], Ship::Context::GetRawInstance()->GetWindow()->GetAspectRatio());
    *x = rect.x; *y = rect.y; *size = rect.size;
    return true;
}
extern "C" uint32_t TouchHud_Buttons() {
    if (!AcceptsTouchInput()) { Reset(); return 0; }
    mapPressed = pendingMap.exchange(false);
    naviPressed = pendingNavi.exchange(false);
    return TouchHud::OcarinaButtons(held.load() | pending.exchange(0), (state.load() & 128) != 0,
                                   CVarGetInteger(CVAR_SETTING("CustomOcarina.Enabled"), 0) != 0);
}
extern "C" int TouchHud_MapPressed() { return AcceptsTouchInput() && mapPressed.exchange(false); }
extern "C" int TouchHud_NaviPressed() { return AcceptsTouchInput() && naviPressed.exchange(false); }
extern "C" void TouchHud_Stick(int8_t* x, int8_t* y) {
    if (!AcceptsTouchInput()) return;
    if (stickX != 0 || stickY != 0) { *x = stickX; *y = stickY; }
}
#else
extern "C" int TouchHud_GetState() { return 0; }
extern "C" int TouchHud_GetBindings(int, int32_t*, int) { return 0; }
extern "C" void TouchHud_SetButton(uint32_t, int) { }
extern "C" void TouchHud_SetStick(int, int) { }
extern "C" void TouchHud_Reset() { }
extern "C" void TouchHud_SetLayout(const float*, int, int, int) { }
extern "C" int TouchHud_WindowIcon(int, const void*, int, int, float, float, float, float) { return 0; }
extern "C" void TouchHud_DrawWindowIcons() {}
extern "C" int TouchHud_IsActive() { return 0; }
extern "C" int TouchHud_SwapCorners() { return 0; }
extern "C" void TouchHud_WalletOrigin(int16_t*, int16_t*) {}
extern "C" int16_t TouchHud_MinimapShift(int16_t) { return 0; }
extern "C" int TouchHud_RegularHudVisible() { return 0; }
extern "C" void TouchHud_SetRegularHudVisible(int) { }
extern "C" void TouchHud_MarkContent(int) { }
extern "C" int TouchHud_MapPressed() { return 0; }
extern "C" int TouchHud_NaviUtilityIcon() { return 0; }
extern "C" int TouchHud_NaviPressed() { return 0; }
extern "C" int TouchHud_ItemHidden(int) { return 0; }
extern "C" int TouchHud_ItemRect(int, int16_t*, int16_t*, int16_t*) { return 0; }
extern "C" uint32_t TouchHud_Buttons() { return 0; }
extern "C" int TouchHud_SetRightStick(int, int) { return 0; }
extern "C" uint32_t TouchHud_RightStick(int8_t*, int8_t*) { return 0; }
extern "C" void TouchHud_Stick(int8_t*, int8_t*) { }
#endif
