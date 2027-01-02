#include <libultraship/bridge.h>
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/Enhancements/RemakeMode.h"
#include "soh/OTRGlobals.h"
#include "soh/ShipInit.hpp"
#include "ManualJump.h"
#include <SDL.h>
#include <ship/Context.h>
#include <ship/controller/controldeck/ControlDeck.h>
#include <ship/controller/controldevice/controller/mapping/sdl/SDLButtonToButtonMapping.h>

extern "C" int ManualJump_NeedsBinding(void) {
    const auto controller = Ship::Context::GetRawInstance()->GetControlDeck()->GetControllerByPort(0);
    const auto button = controller ? controller->GetButton(BTN_CUSTOM_JUMP) : nullptr;
    return button && button->GetAllButtonMappings().empty();
}

extern "C" void ManualJump_EnsureDefaultBinding(void) {
    if (!RemakeMode_ManualJump())
        return;
    const auto controller = Ship::Context::GetRawInstance()->GetControlDeck()->GetControllerByPort(0);
    if (!controller)
        return;
    const auto button = controller->GetButton(BTN_CUSTOM_JUMP);
    if (!button || !button->GetAllButtonMappings().empty())
        return;
    auto mapping =
        std::make_shared<Ship::SDLButtonToButtonMapping>(0, BTN_CUSTOM_JUMP, SDL_CONTROLLER_BUTTON_LEFTSTICK);
    button->AddButtonMapping(mapping);
    mapping->SaveToConfig();
    button->SaveButtonMappingIdsToConfig();
}

extern "C" {
#include "functions.h"
#include "variables.h"
#include "macros.h"
extern PlayState* gPlayState;

// Existing player actions/initializer; keep their implementation and physics in z_player.c.
void Player_Action_Idle(Player* player, PlayState* play);
void Player_Action_80842180(Player* player, PlayState* play); // untargeted walking/running
s32 Player_UpperAction_CarryActor(Player* player, PlayState* play);
s32 func_8083A4A8(Player* player, PlayState* play);
s32 Player_ActionHandler_12(Player* player, PlayState* play);
int Player_IsZTargeting(Player* player);
}

#define CVAR_MANUAL_JUMP CVAR_ENHANCEMENT("ManualJump")
#define CVAR_VAULT_MODE CVAR_ENHANCEMENT("ManualJumpVaultMode")

static Player* sBufferedPlayer = nullptr;
static PlayState* sBufferedPlay = nullptr;
static uint32_t sVaultPressTime = 0;
static bool sVaultPressPending = false;
static constexpr uint32_t VAULT_BUFFER_MS = 180;

static void ClearVaultPress() {
    sVaultPressPending = false;
    sBufferedPlayer = nullptr;
    sBufferedPlay = nullptr;
}

static bool ManualJumpEnabled() {
    return RemakeMode_ManualJump() && !CVarGetInteger(CVAR_SETTING("DisableChanges"), 0);
}

static bool ManualVaultMode() {
    return ManualJumpEnabled() && RemakeMode_VaultMode() == 1;
}

static bool CanManualJump(Player* player, PlayState* play, Input* input) {
    if (!ManualJumpEnabled() || player == nullptr || play == nullptr || input == nullptr ||
        player != GET_PLAYER(play) ||
        (player->actionFunc != Player_Action_Idle && player->actionFunc != Player_Action_80842180)) {
        return false;
    }

    // An allowlist excludes rolls, attacks, climbing, landing, swimming and scripted actions.
    // Check mode flags as well: ordinary actions can remain installed during transitions.
    constexpr uint32_t blockedState1 =
        PLAYER_STATE1_LOADING | PLAYER_STATE1_INPUT_DISABLED | PLAYER_STATE1_DEAD | PLAYER_STATE1_TALKING |
        PLAYER_STATE1_START_CHANGING_HELD_ITEM | PLAYER_STATE1_GETTING_ITEM | PLAYER_STATE1_CHARGING_SPIN_ATTACK |
        PLAYER_STATE1_READY_TO_FIRE | PLAYER_STATE1_SWINGING_BOTTLE | PLAYER_STATE1_HANGING_OFF_LEDGE |
        PLAYER_STATE1_CLIMBING_LEDGE | PLAYER_STATE1_CLIMBING_LADDER | PLAYER_STATE1_FIRST_PERSON |
        PLAYER_STATE1_SHIELDING | PLAYER_STATE1_ON_HORSE | PLAYER_STATE1_DAMAGED | PLAYER_STATE1_IN_WATER |
        PLAYER_STATE1_IN_ITEM_CS | PLAYER_STATE1_IN_CUTSCENE | PLAYER_STATE1_FLOOR_DISABLED;
    constexpr uint32_t blockedState2 =
        PLAYER_STATE2_GRABBED_BY_ENEMY | PLAYER_STATE2_MOVING_DYNAPOLY | PLAYER_STATE2_GRABBING_DYNAPOLY |
        PLAYER_STATE2_UNDERWATER | PLAYER_STATE2_DIVING | PLAYER_STATE2_FROZEN | PLAYER_STATE2_PAUSE_MOST_UPDATING |
        PLAYER_STATE2_CRAWLING | PLAYER_STATE2_HOPPING | PLAYER_STATE2_OCARINA_PLAYING | PLAYER_STATE2_FORCED_VOID_OUT;

    // Only steady carrying may bypass the busy upper body; never pickup/throw transitions.
    const bool validCarry = !(player->stateFlags1 & PLAYER_STATE1_CARRYING_ACTOR) ||
                            (player->heldActor != nullptr && player->heldActor->parent == &player->actor &&
                             player->upperActionFunc == Player_UpperAction_CarryActor);
    return validCarry && (player->actor.bgCheckFlags & BGCHECKFLAG_GROUND) && player->actor.parent == nullptr &&
           !(player->stateFlags1 & blockedState1) && !(player->stateFlags2 & blockedState2) &&
           !(player->stateFlags3 & (PLAYER_STATE3_MIDAIR | PLAYER_STATE3_PAUSE_ACTION_FUNC |
                                    PLAYER_STATE3_FLYING_WITH_HOOKSHOT | PLAYER_STATE3_FORCE_PULL_OCARINA)) &&
           player->meleeWeaponState == 0 && player->itemAction == player->heldItemAction &&
           player->av2.actionVar2 == 0 && player->unk_6AD == 0 && !Player_IsZTargeting(player) &&
           !CHECK_BTN_ANY(input->cur.button, BTN_Z | BTN_R) && !Player_InBlockingCsMode(play, player) &&
           play->csCtx.state == CS_STATE_IDLE && play->pauseCtx.state == 0 && play->pauseCtx.debugState == 0 &&
           gSaveContext.health > 0;
}

// This hook runs even while the pause menu stops player updates. Buffered input
// must not survive a pause, scene change, interruption or elapsed input window.
static void UpdateVaultPress() {
    if (sVaultPressPending && (gPlayState == nullptr || gPlayState != sBufferedPlay ||
                               uint32_t(SDL_GetTicks() - sVaultPressTime) > VAULT_BUFFER_MS ||
                               !CanManualJump(sBufferedPlayer, gPlayState, &gPlayState->state.input[0]))) {
        ClearVaultPress();
    }
}

// This is only a buffer/intent check. The player handler still decides whether
// the obstacle is actually vaultable using its original collision and timer checks.
static bool MovingIntoLowObstacle(Player* player) {
    const s16 wallYawDiff = player->yaw - (player->actor.wallYaw + 0x8000);
    // Types 2/3 are the existing short step-ups: the same fence can be a
    // low vault for adult Link and a step-up for child Link. Type 4 and
    // swimming exits retain their original climbing behavior.
    const bool lowObstacle =
        player->ledgeClimbType == 1 ||
        ((player->ledgeClimbType == 2 || player->ledgeClimbType == 3) &&
         player->yDistToLedge < player->ageProperties->unk_14 && !(player->stateFlags1 & PLAYER_STATE1_IN_WATER));
    return lowObstacle && player->linearVelocity > 0.0f &&
           (player->actor.bgCheckFlags & BGCHECKFLAG_PLAYER_WALL_INTERACT) && ABS(wallYawDiff) < 0x3000;
}

extern "C" int ManualJump_ShouldTraverseObstacle(Player* player, PlayState* play, Input* input) {
    if (!ManualVaultMode()) {
        ClearVaultPress();
        return true;
    }
    if (!CanManualJump(player, play, input) || !MovingIntoLowObstacle(player)) {
        ClearVaultPress();
        return false;
    }
    const bool buffered = sVaultPressPending && sBufferedPlayer == player && sBufferedPlay == play &&
                          uint32_t(SDL_GetTicks() - sVaultPressTime) <= VAULT_BUFFER_MS;
    if (CHECK_BTN_ALL(input->press.button, BTN_CUSTOM_JUMP) || buffered) {
        ClearVaultPress();
        return true;
    }
    return false;
}

static bool TryManualJump(Player* player, PlayState* play, Input* input) {
    if (CanManualJump(player, play, input)) {
        const bool pressed = CHECK_BTN_ALL(input->press.button, BTN_CUSTOM_JUMP);
        if (sVaultPressPending && uint32_t(SDL_GetTicks() - sVaultPressTime) > VAULT_BUFFER_MS) {
            ClearVaultPress();
        }
        if (ManualVaultMode() && MovingIntoLowObstacle(player)) {
            // Idle's ordinary handler list omits handler 12. Reuse that
            // same native handler here rather than duplicating vault logic.
            if (Player_ActionHandler_12(player, play)) {
                return true;
            }
            if (pressed) {
                sBufferedPlayer = player;
                sBufferedPlay = play;
                sVaultPressTime = SDL_GetTicks();
                sVaultPressPending = true;
            }
            if (sVaultPressPending && sBufferedPlayer == player && sBufferedPlay == play) {
                if (uint32_t(SDL_GetTicks() - sVaultPressTime) <= VAULT_BUFFER_MS) {
                    return false;
                }
            } else if (!pressed) {
                return false;
            }
        } else {
            ClearVaultPress();
            if (!pressed) {
                return false;
            }
        }
        ClearVaultPress();
        // The vanilla initializer selects the animation and vertical impulse using linearVelocity.
        // It does not impose a minimum horizontal speed or change yaw: zero stays zero.
        // Subsequent frames use Player_Action_8084411C and unmodified vanilla air control.
        player->fallStartHeight = player->actor.world.pos.y;
        player->fallDistance = 0;
        func_8083A4A8(player, play);
        // The normal-boots formula gives only 1.25 upward speed at rest. Use the
        // existing 6.0 jump impulse as a manual-only minimum, never a horizontal boost.
        if (player->actor.velocity.y < 6.0f) {
            player->actor.velocity.y = 6.0f;
        }
        return true;
    } else {
        ClearVaultPress();
    }
    return false;
}

static void RegisterManualJump() {
    ClearVaultPress();
    COND_HOOK(OnGameFrameUpdate, RemakeMode_ManualJump(), UpdateVaultPress);
    COND_HOOK(OnPlayDestroy, true, ClearVaultPress);
    COND_VB_SHOULD(VB_PLAYER_AUTO_LEDGE_JUMP, RemakeMode_ManualJump(), {
        if (ManualJumpEnabled()) {
            *should = false;
        }
    });
    COND_VB_SHOULD(VB_PLAYER_TRY_MANUAL_JUMP, RemakeMode_ManualJump(), {
        Player* player = va_arg(args, Player*);
        PlayState* play = va_arg(args, PlayState*);
        Input* input = va_arg(args, Input*);
        if (!*should && ManualJumpEnabled()) {
            *should = TryManualJump(player, play, input);
        } else {
            ClearVaultPress();
        }
    });
}

static RegisterShipInitFunc initFunc(RegisterManualJump, { CVAR_MANUAL_JUMP, CVAR_VAULT_MODE, CVAR_REMAKE_MODE,
                                                          CVAR_REMAKE_JUMP, CVAR_REMAKE_VAULT,
                                                          CVAR_SETTING("DisableChanges") });
