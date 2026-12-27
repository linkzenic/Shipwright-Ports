#if defined(__ANDROID__) || defined(__IOS__) || defined(__TVOS__)
#include "soh/ShipInit.hpp"
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/cvar_prefixes.h"
#include <libultraship/bridge/consolevariablebridge.h>
#ifdef __ANDROID__
#include <jni.h>
#include <SDL2/SDL.h>
#else
#include "ios/SOHUpdateCheck.h"
#endif

namespace {
#ifdef __ANDROID__
void SendUpdateEvent(const char* name) {
    auto* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    if (!env) return;
    auto activity = static_cast<jobject>(SDL_AndroidGetActivity());
    if (!activity) return;
    jclass type = env->GetObjectClass(activity);
    jmethodID method = env->GetMethodID(type, name, "()V");
    if (method) env->CallVoidMethod(activity, method);
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteLocalRef(type);
    env->DeleteLocalRef(activity);
}
#endif

void EndLaunchNotice() {
    static bool finished = false;
    if (finished) return;
    finished = true;
#ifdef __ANDROID__
    SendUpdateEvent("endUpdateNoticeFromNative");
#else
    SOHEndAppleUpdateNotice();
#endif
}

static RegisterShipInitFunc registerUpdateNotice([] {
    static bool initialized = false;
    if (initialized) return;
    initialized = true;
    if (!CVarGetInteger(CVAR_SETTING("CheckForUpdates"), 1)) return;
    // FileChooseMain runs before the first file-select draw. Direct loads skip that screen.
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnFileChooseMain>([](void*) { EndLaunchNotice(); });
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnLoadGame>([](int32_t) { EndLaunchNotice(); });
#ifdef __ANDROID__
    SendUpdateEvent("checkForUpdatesFromNative");
#else
    SOHCheckForAppleUpdate();
#endif
});
} // namespace
#endif
