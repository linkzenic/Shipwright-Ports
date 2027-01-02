#pragma once

#include <libultraship/bridge/consolevariablebridge.h>
#include "soh/cvar_prefixes.h"

// Read through an overlay rather than copying values into the player's settings.
// Even an absent preference stays absent across toggles and process restarts.
#define CVAR_REMAKE_MODE CVAR_ENHANCEMENT("RemakeMode.Enabled")
#define CVAR_REMAKE_JUMP CVAR_ENHANCEMENT("RemakeMode.ManualJump")
#define CVAR_REMAKE_VAULT CVAR_ENHANCEMENT("RemakeMode.Vaulting")
#define CVAR_REMAKE_TOUCH(style) CVAR_ENHANCEMENT("RemakeMode.TouchJump." style)
#define CVAR_REMAKE_DASH CVAR_ENHANCEMENT("RemakeMode.RollDash")
#define CVAR_REMAKE_CAMERA CVAR_ENHANCEMENT("RemakeMode.FreeLook")
#define CVAR_REMAKE_QUICK CVAR_ENHANCEMENT("RemakeMode.QuickSelect")
#define CVAR_REMAKE_QUICK_SIZE CVAR_ENHANCEMENT("RemakeMode.QuickSelectSize")
#define CVAR_REMAKE_QUICK_COLOR CVAR_ENHANCEMENT("RemakeMode.QuickSelectColor")
enum { REMAKE_QUICK_AUTO, REMAKE_QUICK_UP, REMAKE_QUICK_OFF };

static inline int RemakeMode_Active(void) {
    return CVarGetInteger(CVAR_REMAKE_MODE, 0) && !CVarGetInteger(CVAR_SETTING("DisableChanges"), 0);
}

static inline int RemakeMode_ManualJump(void) {
    return RemakeMode_Active() ? CVarGetInteger(CVAR_REMAKE_JUMP, 1)
                               : CVarGetInteger(CVAR_ENHANCEMENT("ManualJump"), 0);
}

static inline int RemakeMode_VaultMode(void) {
    int regular = CVarGetInteger(CVAR_ENHANCEMENT("ManualJumpVaultMode"), 1);
    return RemakeMode_Active() ? CVarGetInteger(CVAR_REMAKE_VAULT, regular) : regular;
}

static inline const char* RemakeMode_TouchKey(int style) {
    return style == 1 ? CVAR_REMAKE_TOUCH("N64") :
           style == 2 ? CVAR_REMAKE_TOUCH("GameCube") : CVAR_REMAKE_TOUCH("Modern");
}

static inline int RemakeMode_TouchChoice(int style, int regular) {
    if (RemakeMode_Active() && (style == 2 || style == 3)) return 1; // GameCube and Modern X
    return RemakeMode_Active() ? CVarGetInteger(RemakeMode_TouchKey(style), regular) : regular;
}

static inline int RemakeMode_RollDash(void) {
    return RemakeMode_Active() ? CVarGetInteger(CVAR_REMAKE_DASH, 1)
                               : CVarGetInteger(CVAR_ENHANCEMENT("RollDash"), 0);
}

static inline int RemakeMode_FreeLook(void) {
    return RemakeMode_Active() ? CVarGetInteger(CVAR_REMAKE_CAMERA, 1)
                               : CVarGetInteger(CVAR_SETTING("FreeLook.Enabled"), 0);
}
