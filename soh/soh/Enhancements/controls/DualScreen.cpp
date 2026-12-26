#include "DualScreen.h"
#include "DualScreenPolicy.h"
#include "soh/cvar_prefixes.h"
#include <libultraship/bridge/consolevariablebridge.h>
#include <imgui.h>

#if defined(__ANDROID__) || (defined(__IOS__) && !defined(__TVOS__))
#include "soh/ShipInit.hpp"
#include "soh/util.h"
#include "soh/Enhancements/enhancementTypes.h"
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/Enhancements/controls/ControllerHud.h"
#include <ship/Context.h>
#include <ship/window/Window.h>
#include <ship/window/gui/Gui.h>
#include <ship/window/gui/GuiWindow.h>
#include <fast/Fast3dWindow.h>
#include <fast/interpreter.h>
#ifdef __ANDROID__
#include <jni.h>
#endif
#include <array>
#include <atomic>
#include <mutex>
#include <cstring>
#include <string>
#include <chrono>
extern "C" {
#include "global.h"
#include "soh/Enhancements/game-interactor/GameInteractor_Hooks.h"
#include "textures/icon_item_24_static/icon_item_24_static.h"
void Player_DrawDashboardDoll(PlayState*, int, s16);
u8 BombArrows_HandleEquipCommit(PlayState*, u16, u16*, u16*);
int KaleidoScope_DashboardUpgrade(int row, int* tint);
void* KaleidoScope_LowerFloorTexture(int index);
void* KaleidoScope_LowerPageTile(int items, int tile);
#include "overlays/misc/ovl_kaleido_scope/z_kaleido_scope.h"
extern PlayState* gPlayState;
}
namespace Fast {
void SetAlphaCaptureTarget(int id);
void ReadAlphaCapture(int width, int height, uint8_t* pixels);
bool ReadFramebufferAsync(int slotGroup, int fbId, uint32_t width, uint32_t height, uint16_t* rgba16Buf);
bool ReadAlphaCaptureAsync(uint32_t width, uint32_t height, uint8_t* rgba);
}
namespace {
constexpr int Width = 1280, Height = 960;
std::atomic<bool> surface{ false }, enabled{ false }, focusRequest{ false }, focused{ false }, releaseInput{ false };
std::atomic<bool> controllerFocus{ false };
std::atomic<bool> gameSupported{ false };
std::atomic<int> menuFocusWaitFrames{ 0 };
bool hudTarget = false, capturing = false, readPending = false;
struct CaptureRange {
    Gfx* gate = nullptr;
    Gfx* end = nullptr;
};
constexpr int MaxCaptureRanges = 8;
CaptureRange captureRanges[MaxCaptureRanges]{};
int captureRangeCount = 0;
int activeOverlayRange = -1;
bool captureAllowedThisTick = false;
int lastPublishedPage = -1;
std::chrono::steady_clock::time_point lastCaptureTime{};
std::atomic<int> requestedPage{0}, dollYaw{32300};
int capturedPage = 0, dollFramebuffer = -1, pendingGear = -1, gearScene = -1;
constexpr int DollWidth = 256, DollHeight = 448;
std::array<uint16_t, DollWidth * DollHeight> dollPixels{};
int framebuffer = -1, mapFramebuffer = -1;
struct MapBounds { int x, y, w, h; };
MapBounds mapBounds{};
int dungeonItemIndex = -1;
std::atomic<int> floorRequest{-1};
int floorScene = -1;
int previewFloor = -1;

int FloorLabel(int dungeon, int slot) {
    if (!gMapData || dungeon < 0 || dungeon > SCENE_ICE_CAVERN || slot < 0 || slot >= 8) return 0;
    if (!(gSaveContext.sceneFlags[dungeon].floors & (1u << slot)) && !CHECK_DUNGEON_ITEM(DUNGEON_MAP, dungeon))
        return 0;
    return gMapData->floorID[dungeon][slot];
}

int DungeonItemIndex(int scene) {
    if (scene >= SCENE_DEKU_TREE_BOSS && scene <= SCENE_SHADOW_TEMPLE_BOSS)
        return scene - SCENE_DEKU_TREE_BOSS;
    if (scene == SCENE_GANONDORF_BOSS || scene == SCENE_GANONS_TOWER_COLLAPSE_EXTERIOR ||
        scene == SCENE_GANONS_TOWER_COLLAPSE_INTERIOR || scene == SCENE_INSIDE_GANONS_CASTLE_COLLAPSE)
        return SCENE_GANONS_TOWER;
    if (scene >= SCENE_DEKU_TREE && scene <= SCENE_INSIDE_GANONS_CASTLE)
        return scene;
    return -1;
}
constexpr int MapScale = 2;
constexpr int MapWidth = 320 * MapScale, MapHeight = 240 * MapScale;
std::array<uint8_t, MapWidth * MapHeight * 4> mapPixels{};
std::string sceneName;
std::array<uint16_t, Width * Height> rawPixels{};
std::array<int32_t, Width * Height> pixels{};
std::array<int32_t, Width * Height> stagingPixels{};
std::array<int32_t, 51> status{};
bool waitingForFirstControl = false;
bool openingCutscene = false;
std::array<std::string, 7> labels;
std::mutex snapshotMutex, commandMutex;
int pendingSlot = -1, pendingButton = -1, pendingScene = -1;
uint32_t eligible = 0, targets = 0;
int result = 0;
void EquipDashboardCell(PlayState* play, int cell) {
    if (cell < 0 || cell >= 12) return;
    const int slot = cell / 3;
    int value = cell % 3 + 1;
    if (!CHECK_OWNED_EQUIP(slot, value - 1) || !CHECK_AGE_REQ_EQUIP(slot, value)) return;
    if (CVarGetInteger(CVAR_ENHANCEMENT("EquipmentCanBeRemoved"), 0) && CUR_EQUIP_VALUE(slot) == value) {
        if (slot == EQUIP_TYPE_SWORD) {
            const int toggle = CVarGetInteger(CVAR_ENHANCEMENT("SwordToggle"), SWORD_TOGGLE_NONE);
            if (toggle == SWORD_TOGGLE_BOTH_AGES || (toggle == SWORD_TOGGLE_CHILD && LINK_IS_CHILD)) {
                value = EQUIP_VALUE_SWORD_NONE;
            } else if (value == EQUIP_VALUE_SWORD_BIGGORON &&
                       CHECK_OWNED_EQUIP(EQUIP_TYPE_SWORD, EQUIP_INV_SWORD_MASTER)) {
                value = EQUIP_VALUE_SWORD_MASTER;
            }
        } else {
            value = slot == EQUIP_TYPE_SHIELD ? 0 : 1;
        }
    }
    Inventory_ChangeEquipment(slot, value);
    if (slot == EQUIP_TYPE_SWORD) {
        gSaveContext.equips.buttonItems[0] = value == 0 ? ITEM_NONE : ITEM_SWORD_KOKIRI + value - 1;
        if (value == EQUIP_VALUE_SWORD_BIGGORON) {
            if (gSaveContext.bgsFlag) {
                gSaveContext.swordHealth = 8;
            } else if (CHECK_OWNED_EQUIP_ALT(EQUIP_TYPE_SWORD, EQUIP_INV_SWORD_BROKENGIANTKNIFE)) {
                gSaveContext.equips.buttonItems[0] = ITEM_SWORD_KNIFE;
            }
        }
        if (value == 0) {
            Flags_SetInfTable(INFTABLE_SWORDLESS);
        } else {
            gSaveContext.infTable[29] = 0;
            Flags_UnsetInfTable(INFTABLE_SWORDLESS);
        }
        Interface_LoadItemIcon1(play, 0);
    }
    Player_SetEquipmentData(play, GET_PLAYER(play));
}
bool Safe() {
    return gPlayState && gSaveContext.gameMode == GAMEMODE_NORMAL && gPlayState->pauseCtx.state == 0 &&
           gPlayState->pauseCtx.debugState == 0 && gPlayState->transitionMode == TRANS_MODE_OFF &&
           gPlayState->transitionTrigger == TRANS_TRIGGER_OFF && !GameInteractor::IsGameplayPaused() &&
           GET_PLAYER(gPlayState) && !GET_PLAYER(gPlayState)->actor.parent;
}
void Update() {
    enabled = CVarGetInteger(CVAR_SETTING("DualScreen.Enabled"), 0) != 0;
    gameSupported = gPlayState && gSaveContext.gameMode == GAMEMODE_NORMAL;
    if (waitingForFirstControl && gameSupported) {
        if (gSaveContext.cutsceneIndex >= 0xFFF0 || gPlayState->csCtx.state != CS_STATE_IDLE) {
            openingCutscene = true;
        } else if (gPlayState->transitionMode == TRANS_MODE_OFF && gPlayState->transitionTrigger == TRANS_TRIGGER_OFF &&
                   GET_PLAYER(gPlayState) && !Play_InCsMode(gPlayState)) {
            waitingForFirstControl = openingCutscene = false;
        }
    }
    const auto gui = Ship::Context::GetRawInstance()->GetWindow()->GetGui();
    const bool available = enabled && surface && Safe() && !gui->GetMenuOrMenubarVisible();
    bool menuFocusAccepted = false;
    if (menuFocusWaitFrames > 0) {
        if (available) {
            menuFocusAccepted = true;
            menuFocusWaitFrames = 0;
        } else
            --menuFocusWaitFrames;
    }
    if (!available && menuFocusWaitFrames <= 0 && focusRequest.exchange(false) && controllerFocus.exchange(false))
        releaseInput = true;
    focused = available && focusRequest;
    eligible = targets = 0;
    if (available) {
        for (int slot = 0; slot < 24; ++slot) {
            const int item = gSaveContext.inventory.items[slot];
            // Quest items and masks retain their existing age rules. Magic arrows need the bow.
            const bool ageAllowed = CHECK_AGE_REQ_SLOT(slot);
            const bool arrow = item == ITEM_ARROW_FIRE || item == ITEM_ARROW_ICE || item == ITEM_ARROW_LIGHT;
            if (item != ITEM_NONE && ageAllowed && (!arrow || INV_CONTENT(ITEM_BOW) == ITEM_BOW))
                eligible |= 1u << slot;
        }
        targets = 7; // C-left, C-down, C-right
        if (ControllerHud_DpadEquipsEnabled()) {
            const uint16_t allowed = ControllerHud_AssignableDpadButtons();
            const uint16_t masks[] = { BTN_DUP, BTN_DDOWN, BTN_DLEFT, BTN_DRIGHT };
            for (int i = 0; i < 4; ++i)
                if (allowed & masks[i])
                    targets |= 1u << (i + 3);
        }
    }
    {
        std::lock_guard lock(commandMutex);
        if (pendingGear >= 0) {
            if (available && requestedPage == 2 && gPlayState->sceneNum == gearScene)
                EquipDashboardCell(gPlayState, pendingGear);
            pendingGear = -1;
        }
        if (pendingSlot >= 0) {
            result = -1;
            if (DualScreenPolicy::CanAssign(focused, gPlayState && pendingScene == gPlayState->sceneNum, eligible,
                                            targets, pendingSlot, pendingButton)) {
                const int destination = pendingButton - 1;
                u16 item = gSaveContext.inventory.items[pendingSlot];
                const bool arrow = item == ITEM_ARROW_FIRE || item == ITEM_ARROW_ICE || item == ITEM_ARROW_LIGHT;
                u16 inventorySlot =
                    arrow && !CVarGetInteger(CVAR_ENHANCEMENT("SeparateArrows"), 0) ? SLOT_BOW : pendingSlot;
                if (arrow)
                    item = ITEM_BOW_ARROW_FIRE + (item == ITEM_ARROW_FIRE ? 0 : item == ITEM_ARROW_ICE ? 1 : 2);
                if (!BombArrows_HandleEquipCommit(gPlayState, pendingButton, &item, &inventorySlot))
                    DualScreenPolicy::SwapDuplicate(inventorySlot, destination, gSaveContext.equips.buttonItems,
                                                    gSaveContext.equips.cButtonSlots, [&](int button) {
                                                        if (gSaveContext.equips.buttonItems[button] != ITEM_NONE)
                                                            Interface_LoadItemIcon2(gPlayState, button);
                                                    });
                gSaveContext.equips.buttonItems[pendingButton] = item;
                gSaveContext.equips.cButtonSlots[destination] = inventorySlot;
                Interface_LoadItemIcon1(gPlayState, pendingButton);
                result = 1;
            }
            pendingSlot = pendingButton = -1;
        }
    }
    std::lock_guard lock(snapshotMutex);
    status[0] = enabled ? (CVarGetInteger(CVAR_SETTING("DualScreen.ControllerShortcut"), 0) ? 3 : 1) : 0;
    status[32] = CVarGetInteger(CVAR_SETTING("DualScreen.Guide"), 0);
    status[33] = IS_MASTER_QUEST ? 1 : 0;
    status[38] = openingCutscene;
    status[34] = gSaveContext.fileNum;
    status[35] = gSaveContext.equips.equipment;
    status[36] = gSaveContext.inventory.equipment;
    status[1] = available;
    status[2] = focused;
    status[3] = eligible;
    status[4] = targets;
    status[5] = result;
    status[6] = gPlayState && gSaveContext.gameMode == GAMEMODE_NORMAL ? gPlayState->sceneNum : -1;
    status[49] = status[6] >= SCENE_DEKU_TREE && status[6] <= SCENE_ICE_CAVERN && gMapData &&
                 gMapData->dgnMinimapCount[status[6]] > 0 && gPlayState->interfaceCtx.mapSegment[0] &&
                 DualScreen_ShowMap();
    sceneName = status[6] >= 0 ? SohUtils::GetSceneName(status[6]) : "";
    if (menuFocusAccepted)
        ++status[8];
    for (int i = 0; i < 7; ++i)
        labels[i] = ControllerHud_SlotLabel(i + 1);
}
void ResetSession(int32_t) {
    waitingForFirstControl = true;
    openingCutscene = false;
    floorRequest = floorScene = previewFloor = -1;
    requestedPage = 0;
    dollYaw = 32300;
    focusRequest = focused = false;
    menuFocusWaitFrames = 0;
    releaseInput = true;
    {
        std::lock_guard lock(snapshotMutex);
        ++status[37]; // Distinguish a new save load from a room transition.
        status[7] = 0;
        readPending = false;
        captureRangeCount = 0;
        activeOverlayRange = -1;
        captureAllowedThisTick = false;
        lastPublishedPage = -1;
        lastCaptureTime = {};
    }
    std::lock_guard lock(commandMutex);
    pendingSlot = pendingButton = pendingGear = -1;
}
RegisterShipInitFunc init([] {
#if defined(__IOS__) && !defined(__TVOS__)
    SOHDuoStartDashboard();
#endif
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnGameFrameUpdate>(Update);
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnLoadGame>(ResetSession);
    GameInteractor::Instance->RegisterGameHook<GameInteractor::OnExitGame>(ResetSession);
});
} // namespace
extern "C" int DualScreen_HudTarget() {
    return hudTarget;
}
extern "C" int DualScreen_UsingBottom() {
    return enabled && surface && gameSupported;
}
extern "C" int DualScreen_HidesWorldHud() {
    return DualScreen_UsingBottom() && !CVarGetInteger(CVAR_SETTING("DualScreen.ShowTopHud"), 0);
}
extern "C" int DualScreen_MirrorHud() {
    return capturing && CVarGetInteger(CVAR_SETTING("DualScreen.ShowTopHud"), 0);
}
extern "C" int DualScreen_ShowMap() {
    return CVarGetInteger(CVAR_SETTING("DualScreen.LiveMap"), 1);
}
extern "C" int DualScreen_IsAssigning() {
    return focusRequest && controllerFocus && surface && enabled;
}
extern "C" void DualScreen_FilterPad(OSContPad* pad) {
    if (DualScreen_IsAssigning() || releaseInput) {
        if (!DualScreen_IsAssigning() && pad->button == 0)
            releaseInput = false;
        pad->button = 0;
        pad->stick_x = pad->stick_y = pad->right_stick_x = pad->right_stick_y = 0;
    }
}
extern "C" void DualScreen_Bottom(PlayState* play) {
    if (!capturing)
        return;
    hudTarget = true;
    OPEN_DISPS(play->state.gfxCtx);
    if (activeOverlayRange < 0 && captureRangeCount < MaxCaptureRanges) {
        Gfx* gate = OVERLAY_DISP++;
        gSPNoOp(gate);
        captureRanges[captureRangeCount] = { gate, nullptr };
        activeOverlayRange = captureRangeCount++;
    }
    gsSPSetFB(OVERLAY_DISP++, framebuffer);
    gSPViewport(OVERLAY_DISP++, &play->interfaceCtx.view.vp);
    gDPSetScissor(OVERLAY_DISP++, G_SC_NON_INTERLACE, 0, 0, 320, 240);
    CLOSE_DISPS(play->state.gfxCtx);
}
extern "C" void DualScreen_Top(PlayState* play) {
    if (!capturing)
        return;
    hudTarget = false;
    OPEN_DISPS(play->state.gfxCtx);
    gsSPResetFB(OVERLAY_DISP++);
    if (activeOverlayRange >= 0) {
        captureRanges[activeOverlayRange].end = OVERLAY_DISP;
        activeOverlayRange = -1;
    }
    // Keep top-screen overlay state self-contained when non-final interpolated passes
    // branch around the offscreen Dual Screen capture ranges.
    gSPSegment(OVERLAY_DISP++, 0x02, reinterpret_cast<uintptr_t>(play->interfaceCtx.parameterSegment));
    gSPSegment(OVERLAY_DISP++, 0x07, reinterpret_cast<uintptr_t>(play->interfaceCtx.doActionSegment));
    gSPSegment(OVERLAY_DISP++, 0x08, reinterpret_cast<uintptr_t>(play->interfaceCtx.iconItemSegment));
    gSPSegment(OVERLAY_DISP++, 0x0B, reinterpret_cast<uintptr_t>(play->interfaceCtx.mapSegment));
    if (play->interfaceCtx.view.projectionPtr != nullptr) {
        gSPMatrix(OVERLAY_DISP++,
                  CVarGetInteger(CVAR_ENHANCEMENT("MirroredWorld"), 0) ? play->interfaceCtx.view.projectionFlippedPtr
                                                                       : play->interfaceCtx.view.projectionPtr,
                  G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_PROJECTION);
    }
    gSPMatrix(OVERLAY_DISP++, &gMtxClear, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPViewport(OVERLAY_DISP++, &play->interfaceCtx.view.vp);
    const auto& viewport = play->interfaceCtx.view.viewport;
    gDPSetScissor(OVERLAY_DISP++, G_SC_NON_INTERLACE, viewport.leftX, viewport.topY, viewport.rightX, viewport.bottomY);
    CLOSE_DISPS(play->state.gfxCtx);
}
extern "C" void DualScreen_MapBounds(int x, int y, int w, int h) {
    if (hudTarget) mapBounds = { x, y, w, h };
}
extern "C" void DualScreen_DrawMap(PlayState* play) {
    if (capturedPage != 0 || previewFloor >= 0) return;
    OPEN_DISPS(play->state.gfxCtx);
    gsSPSetFB(OVERLAY_DISP++, mapFramebuffer);
    // Compass arrows use projected vertices, unlike the map texture rectangle.
    gSPViewport(OVERLAY_DISP++, &play->interfaceCtx.view.vp);
    gDPSetScissor(OVERLAY_DISP++, G_SC_NON_INTERLACE, 0, 0, 320, 240);
#if defined(__IOS__) && !defined(__TVOS__)
    // Metal loads the previous contents on a render-target switch. Start a new minimap
    // before drawing the current room and Link's position.
    gDPPipeSync(OVERLAY_DISP++);
    gDPSetCycleType(OVERLAY_DISP++, G_CYC_FILL);
    gDPSetFillColor(OVERLAY_DISP++, 0);
    gDPFillRectangle(OVERLAY_DISP++, 0, 0, 319, 239);
    gDPPipeSync(OVERLAY_DISP++);
    Gfx_SetupDL_39Overlay(play->state.gfxCtx);
#endif
    CLOSE_DISPS(play->state.gfxCtx);
    mapBounds = {};
    Minimap_Draw(play);
    DualScreen_Bottom(play);
}
extern "C" void DualScreen_BeginHud(PlayState* play) {
    mapBounds = {};
    captureRangeCount = 0;
    activeOverlayRange = -1;
    captureAllowedThisTick = false;
    capturing = enabled && surface && gSaveContext.gameMode == GAMEMODE_NORMAL;
#if defined(__IOS__) && !defined(__TVOS__)
    if (capturing) {
        const auto gui = Ship::Context::GetRawInstance()->GetWindow()->GetGui();
        if (gui && gui->GetMenuOrMenubarVisible()) {
            capturing = false;
            readPending = false;
        }
    }
#endif
    if (!capturing)
        return;
    if (framebuffer < 0) {
        auto window = std::dynamic_pointer_cast<Fast::Fast3dWindow>(Ship::Context::GetRawInstance()->GetWindow());
        auto interpreter = window ? window->GetInterpreterWeak().lock() : nullptr;
        if (!interpreter) {
            capturing = false;
            return;
        }
        framebuffer = interpreter->CreateFixedScaledFrameBuffer(Width, Height, 320, 240);
        mapFramebuffer = interpreter->CreateFixedScaledFrameBuffer(MapWidth, MapHeight, 320, 240);
#ifdef __ANDROID__
        Fast::SetAlphaCaptureTarget(mapFramebuffer);
#endif
    }
    DualScreen_Bottom(play);
    // Pause pages move the HUD and suppress the minimap. Keep the last gameplay snapshot.
    if (play->pauseCtx.state || play->pauseCtx.debugState) return;
    OPEN_DISPS(play->state.gfxCtx);
    gDPPipeSync(OVERLAY_DISP++);
    gDPSetCycleType(OVERLAY_DISP++, G_CYC_FILL);
    gDPSetFillColor(OVERLAY_DISP++, 0x10851085);
    gDPFillRectangle(OVERLAY_DISP++, 0, 0, 319, 239);
    gDPPipeSync(OVERLAY_DISP++);
    Gfx_SetupDL_39Overlay(play->state.gfxCtx);
    gDPSetCombineMode(OVERLAY_DISP++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);
    const bool items = requestedPage == 1 || (focused && requestedPage != 0);
    capturedPage = requestedPage == 2 ? 2 : items ? 1 : 0;
    if (capturedPage == 2) {
        if (dollFramebuffer < 0) {
            auto window = std::dynamic_pointer_cast<Fast::Fast3dWindow>(Ship::Context::GetRawInstance()->GetWindow());
            if (auto interpreter = window->GetInterpreterWeak().lock())
                dollFramebuffer = interpreter->CreateFixedScaledFrameBuffer(DollWidth, DollHeight, 64, 112);
        }
        if (dollFramebuffer >= 0) {
            int workRange = -1;
            if (captureRangeCount < MaxCaptureRanges) {
                Gfx* gate = WORK_DISP++;
                gSPNoOp(gate);
                captureRanges[captureRangeCount] = { gate, nullptr };
                workRange = captureRangeCount++;
            }
            Player_DrawDashboardDoll(play, dollFramebuffer, dollYaw);
            if (workRange >= 0) {
                captureRanges[workRange].end = WORK_DISP;
            }
        }
    }
    dungeonItemIndex = DungeonItemIndex(play->sceneNum);
    if (floorScene != play->sceneNum || capturedPage != 0 || !DualScreen_ShowMap()) floorRequest = -1;
    floorScene = play->sceneNum;
    const int slot = floorRequest.load();
    previewFloor = FloorLabel(dungeonItemIndex, slot) ? slot : -1;
    gDPSetPrimColor(OVERLAY_DISP++, 0, 0, capturedPage == 2 ? 164 : items ? 228 : 188, capturedPage == 2 ? 201 : items ? 208 : 206, capturedPage == 2 ? 146 : items ? 132 : 245, 255);
    for (int tile = 0; tile < 15; ++tile) {
        const int x = 64 + tile / 5 * 64, y = 80 + tile % 5 * 26;
        gDPLoadTextureBlock(OVERLAY_DISP++, KaleidoScope_LowerPageTile(capturedPage, tile), G_IM_FMT_IA, G_IM_SIZ_8b,
                            80, 32, 0, G_TX_CLAMP, G_TX_CLAMP, 0, 0, 0, 0);
        gSPWideTextureRectangle(OVERLAY_DISP++, x*4, y*4, (x+64)*4, (y+26)*4, G_TX_RENDERTILE, 0, 0, 1280, 1260);
    }
    if (!capturedPage && dungeonItemIndex < 0) {
        // One uninterrupted swath of the active map parchment, inside the original beveled frame.
        for (int row = 0; row < 5; ++row) {
            const int tileY = 80 + row * 26;
            const int top = std::max(97, tileY), bottom = std::min(202, tileY + 26);
            gDPLoadTextureBlock(OVERLAY_DISP++, KaleidoScope_LowerPageTile(0, 5 + row), G_IM_FMT_IA, G_IM_SIZ_8b,
                                80, 32, 0, G_TX_CLAMP, G_TX_CLAMP, 0, 0, 0, 0);
            gSPWideTextureRectangle(OVERLAY_DISP++, 73*4, top*4, 247*4, bottom*4, G_TX_RENDERTILE,
                                    0, (top - tileY)*1260/32, (80 << 10) / 174, 1260);
        }
    } else if (!capturedPage) {
        if (previewFloor >= 0) {
            const int base = gMapData->dgnMinimapTexIndexBase[dungeonItemIndex] +
                             gMapData->floorTexIndexOffset[dungeonItemIndex][previewFloor];
            auto* palette = static_cast<u8*>(Graph_Alloc(play->state.gfxCtx, 32));
            memset(palette, 0, 32);
            if (CHECK_DUNGEON_ITEM(DUNGEON_MAP, dungeonItemIndex)) palette[31] = 1;
            for (int i = 0; i < std::min<int>(14, gMapData->maxPaletteCount[dungeonItemIndex]); ++i) {
                int room = gMapData->paletteRoom[dungeonItemIndex][previewFloor][i];
                if (room < 0 || room >= 32 || !(gSaveContext.sceneFlags[dungeonItemIndex].rooms & (1u << room))) continue;
                int ink = gMapData->roomPalette[dungeonItemIndex][room];
                if (ink >= 0 && ink < 16) { palette[2*ink] = 2; palette[2*ink+1] = 0xbf; }
            }
            gDPSetPrimColor(OVERLAY_DISP++, 0, 0, 255, 255, 255, 255);
            gDPLoadTLUT_pal16(OVERLAY_DISP++, 0, palette);
            gDPSetTextureLUT(OVERLAY_DISP++, G_TT_RGBA16);
            bool mirror = CVarGetInteger(CVAR_ENHANCEMENT("MirroredWorld"), 0);
            for (int half = 0; half < 2; ++half) {
                void* texture = KaleidoScope_LowerFloorTexture(base + half);
                if (!texture) continue;
                int x = 127 + (mirror ? 1-half : half)*42;
                gDPLoadTextureBlock_4b(OVERLAY_DISP++, texture, G_IM_FMT_CI, 48, 85, 0,
                                       G_TX_CLAMP, G_TX_CLAMP, 0, 0, 0, 0);
                gSPWideTextureRectangle(OVERLAY_DISP++, x*4, 111*4, (x+42)*4, 185*4, G_TX_RENDERTILE,
                                        mirror ? 47*32 : 0, 0, mirror ? -1170 : 1170, 1176);
            }
            gDPSetTextureLUT(OVERLAY_DISP++, G_TT_NONE);
        }
        static const void* icons[] = { gQuestIconDungeonBossKeyTex, gQuestIconDungeonCompassTex, gQuestIconDungeonMapTex };
        gDPSetPrimColor(OVERLAY_DISP++, 0, 0, 255, 255, 255, 255);
        for (int i = 0; i < 3; ++i) {
            if (!CHECK_DUNGEON_ITEM(i, dungeonItemIndex)) continue;
            const int x = 216, y = 123 + i * 24, size = 19;
            gDPLoadTextureBlock(OVERLAY_DISP++, icons[i], G_IM_FMT_RGBA, G_IM_SIZ_32b, 24, 24, 0,
                                G_TX_CLAMP, G_TX_CLAMP, 0, 0, 0, 0);
            gSPWideTextureRectangle(OVERLAY_DISP++, x*4, y*4, (x+size)*4, (y+size)*4, G_TX_RENDERTILE,
                                    0, 0, (24 << 10) / size, (24 << 10) / size);
        }
    }
    {
        std::lock_guard lock(snapshotMutex);
        status[50] = ControllerHud_IsActive() ? CVarGetInteger(CVAR_SETTING("ControllerHud.Style"), 0) : 0;
        status[30] = (gSaveContext.healthCapacity > 0xA0 ? 10 : 0) + (gSaveContext.isMagicAcquired ? 8 : 0);
        for (int i = 0; i < 7; ++i) {
            int16_t x = 0, y = 0, size = 0;
            if (!ControllerHud_PlateRect(i + 1, &x, &y, &size)) {
                static constexpr int xs[] = { C_LEFT_BUTTON_X, C_DOWN_BUTTON_X, C_RIGHT_BUTTON_X,
                                              DPAD_UP_X, DPAD_DOWN_X, DPAD_LEFT_X, DPAD_RIGHT_X };
                static constexpr int ys[] = { C_LEFT_BUTTON_Y, C_DOWN_BUTTON_Y, C_RIGHT_BUTTON_Y,
                                              DPAD_UP_Y, DPAD_DOWN_Y, DPAD_LEFT_Y, DPAD_RIGHT_Y };
                x = xs[i]; y = ys[i]; size = i < 3 ? 24 : 16;
            }
            status[9+i*3] = x;
            status[10+i*3] = y;
            status[11+i*3] = size;
        }
    }
    CLOSE_DISPS(play->state.gfxCtx);
}
extern "C" void DualScreen_EndHud(PlayState* play) {
    if (!capturing)
        return;
    if (play->pauseCtx.state || play->pauseCtx.debugState) {
        DualScreen_Top(play);
        capturing = false;
        readPending = false;
        return;
    }
    OPEN_DISPS(play->state.gfxCtx);
    if (capturedPage == 2) {
        Gfx_SetupDL_39Overlay(play->state.gfxCtx);
        gDPSetCombineMode(OVERLAY_DISP++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);
        for (int cell = 0; cell < 16; ++cell) {
            int x, y, item, tint;
            if (cell >= 12) {
                const int row = cell - 12;
                item = KaleidoScope_DashboardUpgrade(row, &tint);
                if (item == ITEM_NONE) continue;
                x = 71;
                y = 100 + row * 26;
            } else {
                int row = cell / 3, col = cell % 3;
                if (!CHECK_OWNED_EQUIP(row, col)) continue;
                item = ITEM_SWORD_KOKIRI + cell;
                if (item == ITEM_SWORD_BGS && !gSaveContext.bgsFlag && CHECK_OWNED_EQUIP_ALT(EQUIP_TYPE_SWORD, EQUIP_INV_SWORD_BROKENGIANTKNIFE)) item = ITEM_SWORD_KNIFE;
                x = 166 + col * 25;
                y = 99 + row * 24;
                tint = CHECK_AGE_REQ_EQUIP(row, col + 1) ? 255 : 100;
            }
            gDPSetPrimColor(OVERLAY_DISP++, 0, 0, tint, tint, tint, 255);
            gDPLoadTextureBlock(OVERLAY_DISP++, gItemIcons[item], G_IM_FMT_RGBA, G_IM_SIZ_32b, 32, 32, 0, G_TX_CLAMP, G_TX_CLAMP, 0, 0, 0, 0);
            gSPWideTextureRectangle(OVERLAY_DISP++, x*4, y*4, (x+21)*4, (y+21)*4, G_TX_RENDERTILE, 0, 0, (32<<10)/21, (32<<10)/21);
        }
    } else if (capturedPage == 1) {
        Gfx_SetupDL_39Overlay(play->state.gfxCtx);
        gDPSetCombineMode(OVERLAY_DISP++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);
        for (int slot = 0; slot < 24; ++slot) {
            const int item = gSaveContext.inventory.items[slot];
            if (item == ITEM_NONE)
                continue;
            const int x = 84 + (slot % 6) * 26, y = 99 + (slot / 6) * 25;
            gDPSetPrimColor(OVERLAY_DISP++, 0, 0, 255, 255, 255, (eligible & (1u << slot)) ? 255 : 80);
            const char* icon = static_cast<const char*>(gItemIcons[item]);
            gDPLoadTextureBlock(OVERLAY_DISP++, icon, G_IM_FMT_RGBA, G_IM_SIZ_32b, 32, 32, 0, G_TX_CLAMP,
                                G_TX_CLAMP, 0, 0, 0, 0);
            gSPWideTextureRectangle(OVERLAY_DISP++, x * 4, y * 4, (x + 22) * 4, (y + 22) * 4, G_TX_RENDERTILE, 0, 0,
                                    (32 << 10) / 22, (32 << 10) / 22);
        }
    }
    CLOSE_DISPS(play->state.gfxCtx);
    readPending = true;
    DualScreen_Top(play);
    capturing = false;
}
extern "C" void DualScreen_PreparePass(int finalPass) {
    if (captureRangeCount <= 0)
        return;
    bool runCapture = false;
    if (finalPass && readPending) {
        const auto now = std::chrono::steady_clock::now();
        bool needImmediate = false;
        {
            std::lock_guard lock(snapshotMutex);
            needImmediate = (status[7] == 0) || (capturedPage != lastPublishedPage);
        }
        if (needImmediate || lastCaptureTime == std::chrono::steady_clock::time_point{} ||
            now - lastCaptureTime >= std::chrono::milliseconds(66)) {
            runCapture = true;
            lastCaptureTime = now;
        }
    }
    captureAllowedThisTick = runCapture;
    for (int i = 0; i < captureRangeCount; ++i) {
        if (captureRanges[i].gate && captureRanges[i].end) {
            if (runCapture) {
                gSPNoOp(captureRanges[i].gate);
            } else {
                gSPBranchList(captureRanges[i].gate, captureRanges[i].end);
            }
        }
    }
    if (finalPass) {
        captureRangeCount = 0;
        activeOverlayRange = -1;
    }
}
extern "C" void DualScreen_PublishFrame() {
    if (!readPending)
        return;
    readPending = false;
    if (!captureAllowedThisTick)
        return;
    captureAllowedThisTick = false;
    // Read once after interpolation finishes, rather than stalling the GPU on every interpolated frame.
    auto window = std::dynamic_pointer_cast<Fast::Fast3dWindow>(Ship::Context::GetRawInstance()->GetWindow());
    auto interpreter = window ? window->GetInterpreterWeak().lock() : nullptr;
    if (!interpreter)
        return;
#ifdef __ANDROID__
    if (!Fast::ReadFramebufferAsync(0, framebuffer, Width, Height, rawPixels.data()))
        return;
#else
    interpreter->GetCurrentRenderingAPI()->ReadFramebufferToCPU(framebuffer, Width, Height, rawPixels.data());
#endif
    // Composite the map and its compass markers from the same top-down readback.
    // Sampling the Android render target as an ordinary game texture gave a black quad.
    const auto [mx, my, mw, mh] = mapBounds;
    if (capturedPage == 2 && dollFramebuffer >= 0) {
#ifdef __ANDROID__
        const bool haveDoll = Fast::ReadFramebufferAsync(2, dollFramebuffer, DollWidth, DollHeight, dollPixels.data());
#else
        interpreter->GetCurrentRenderingAPI()->ReadFramebufferToCPU(dollFramebuffer, DollWidth, DollHeight, dollPixels.data());
        const bool haveDoll = true;
#endif
        if (haveDoll) {
            for (int y = 0; y < 384; ++y)
                for (int x = 0; x < 220; ++x) {
                    uint16_t pixel = dollPixels[(y*DollHeight/384)*DollWidth + x*DollWidth/220];
                    if (pixel >> 1) rawPixels[(100*4+y)*Width + 104*4+x] = pixel;
                }
        }
    }
    if (!capturedPage && previewFloor < 0 && mw > 0 && mh > 0) {
#ifdef __ANDROID__
        const bool haveMap = Fast::ReadAlphaCaptureAsync(MapWidth, MapHeight, mapPixels.data());
#else
        static std::array<uint16_t, MapWidth * MapHeight> metalMap{};
        interpreter->GetCurrentRenderingAPI()->ReadFramebufferToCPU(mapFramebuffer, MapWidth, MapHeight, metalMap.data());
        for (size_t i = 0; i < metalMap.size(); ++i) {
            const auto color = metalMap[i];
            mapPixels[4*i] = ((color >> 11) & 31) * 255 / 31;
            mapPixels[4*i+1] = ((color >> 6) & 31) * 255 / 31;
            mapPixels[4*i+2] = ((color >> 1) & 31) * 255 / 31;
            mapPixels[4*i+3] = color >> 1 ? 255 : 0;
        }
        const bool haveMap = true;
#endif
        if (haveMap) {
            // Dungeon artwork starts its item column at x=213. Keep a gutter to its left.
            const int mapLeft = dungeonItemIndex >= 0 ? 126 : 78, mapRight = dungeonItemIndex >= 0 ? 209 : 242;
            const float scale = std::min(static_cast<float>(mapRight - mapLeft) / mw, 94.f / mh) * 4;
            const int w = mw * scale, h = mh * scale;
            const int left = ((mapLeft + mapRight) * 4 - w) / 2, top = 151 * 4 - h / 2;
            for (int y = 0; y < h; ++y) {
                const int sy = my * MapScale + y * (mh * MapScale) / h;
                if (sy < 0 || sy >= MapHeight) continue;
                for (int x = 0; x < w; ++x) {
                    const int sx = mx * MapScale + x * (mw * MapScale) / w;
                    if (sx < 0 || sx >= MapWidth) continue;
                    const auto* rgba = &mapPixels[(sy * MapWidth + sx) * 4];
                    if (!rgba[3]) continue;
                    auto& dst = rawPixels[(top + y) * Width + left + x];
                    // RGB is already premultiplied by the GPU; add the visible portion of the page.
                    auto channel = [&](int index, int shift) {
                        return std::min(31, (rgba[index] * 31 + ((dst >> shift) & 31) * (255 - rgba[3]) + 127) / 255);
                    };
                    dst = (channel(0, 11) << 11) | (channel(1, 6) << 6) | (channel(2, 1) << 1) | 1;
                }
            }
        }
    }
    for (int y = 0; y < Height; ++y)
        for (int x = 0; x < Width; ++x) {
            // The engine's offscreen OpenGL framebuffers invert Y while drawing, so CPU rows are already top-down.
            const uint16_t v = rawPixels[y * Width + x];
            const int r = (v >> 11) & 31, g = (v >> 6) & 31, b = (v >> 1) & 31;
            stagingPixels[y * Width + x] = 0xff000000u | ((r * 255 / 31) << 16) | ((g * 255 / 31) << 8) | (b * 255 / 31);
        }
    std::lock_guard lock(snapshotMutex);
    pixels.swap(stagingPixels);
    status[39] = VREG(30);
    status[40] = previewFloor;
    for (int slot = 0; slot < 8; ++slot)
        status[41 + slot] = DualScreen_ShowMap() ? FloorLabel(dungeonItemIndex, slot) : 0;
    status[31] = capturedPage;
    lastPublishedPage = capturedPage;
    ++status[7];
}
extern "C" void DualScreen_SetSurface(bool ready) {
    surface = ready;
    if (!ready) {
        focusRequest = focused = false;
        menuFocusWaitFrames = 0;
        releaseInput = true;
    }
}
extern "C" void DualScreen_SetFocus(bool value, bool controller) {
    if (controllerFocus.exchange(value && controller) && !controller)
        releaseInput = true;
    focusRequest = value;
    if (!value) {
        focused = false;
        menuFocusWaitFrames = 0;
    }
}
extern "C" void DualScreen_SetFloor(int slot) { floorRequest = slot; }
extern "C" void DualScreen_SetPage(int page) { requestedPage = page; }
extern "C" void DualScreen_SetRotate(int delta) { dollYaw.fetch_add(delta); }
extern "C" void DualScreen_SetGear(int cell, int scene) {
    std::lock_guard lock(commandMutex);
    pendingGear = cell;
    gearScene = scene;
}
extern "C" void DualScreen_SetAssign(int slot, int button, int scene) {
    std::lock_guard lock(commandMutex);
    pendingSlot = slot;
    pendingButton = button;
    pendingScene = scene;
}
#ifndef __ANDROID__
extern "C" void DualScreen_ReadDashboard(int32_t* state, int32_t* frame, int lastFrame, char* title, size_t capacity) {
    std::lock_guard lock(snapshotMutex);
    std::copy(status.begin(), status.end(), state);
    if (status[7] > 0 && status[7] != lastFrame && frame)
        std::copy(pixels.begin(), pixels.end(), frame);
    if (capacity) snprintf(title, capacity, "%s", sceneName.c_str());
}
#else
extern "C" JNIEXPORT jintArray JNICALL Java_com_dishii_soh_MainActivity_dualScreenState(JNIEnv* env, jobject) {
    std::lock_guard lock(snapshotMutex);
    auto array = env->NewIntArray(status.size());
    if (array)
        env->SetIntArrayRegion(array, 0, status.size(), status.data());
    return array;
}
extern "C" JNIEXPORT jboolean JNICALL Java_com_dishii_soh_MainActivity_dualScreenPixels(JNIEnv* env, jobject,
                                                                                        jintArray array) {
    if (!array || env->GetArrayLength(array) != Width * Height)
        return false;
    std::lock_guard lock(snapshotMutex);
    if (!status[7])
        return false;
    env->SetIntArrayRegion(array, 0, pixels.size(), pixels.data());
    return !env->ExceptionCheck();
}
extern "C" JNIEXPORT jobjectArray JNICALL Java_com_dishii_soh_MainActivity_dualScreenLabels(JNIEnv* env, jobject) {
    const auto stringClass = env->FindClass("java/lang/String");
    if (!stringClass)
        return nullptr;
    auto array = env->NewObjectArray(8, stringClass, nullptr);
    if (!array)
        return nullptr;
    std::lock_guard lock(snapshotMutex);
    for (int i = 0; i < 7; ++i) {
        auto label = env->NewStringUTF(labels[i].c_str());
        if (!label)
            return nullptr;
        env->SetObjectArrayElement(array, i, label);
        env->DeleteLocalRef(label);
    }
    auto name = env->NewStringUTF(sceneName.c_str());
    if (name) env->SetObjectArrayElement(array, 7, name);
    return array;
}
extern "C" JNIEXPORT void JNICALL Java_com_dishii_soh_MainActivity_dualScreenSurface(JNIEnv*, jobject, jboolean ready) {
    DualScreen_SetSurface(ready);
}
extern "C" JNIEXPORT void JNICALL Java_com_dishii_soh_MainActivity_dualScreenFocus(JNIEnv*, jobject, jboolean value, jboolean controller) {
    DualScreen_SetFocus(value, controller);
}
extern "C" JNIEXPORT void JNICALL Java_com_dishii_soh_MainActivity_dualScreenFloor(JNIEnv*, jobject, jint slot) {
    DualScreen_SetFloor(slot);
}
extern "C" JNIEXPORT void JNICALL Java_com_dishii_soh_MainActivity_dualScreenPage(JNIEnv*, jobject, jint page) {
    DualScreen_SetPage(page);
}
extern "C" JNIEXPORT void JNICALL Java_com_dishii_soh_MainActivity_dualScreenRotate(JNIEnv*, jobject, jint delta) {
    DualScreen_SetRotate(delta);
}
extern "C" JNIEXPORT void JNICALL Java_com_dishii_soh_MainActivity_dualScreenGear(JNIEnv*, jobject, jint cell, jint scene) {
    DualScreen_SetGear(cell, scene);
}
extern "C" JNIEXPORT void JNICALL Java_com_dishii_soh_MainActivity_dualScreenAssign(JNIEnv*, jobject, jint slot, jint button, jint scene) {
    DualScreen_SetAssign(slot, button, scene);
}

#endif
#else
extern "C" int DualScreen_HidesWorldHud() { return 0; }
extern "C" int DualScreen_MirrorHud() { return 0; }
extern "C" int DualScreen_HudTarget() {
    return 0;
}
extern "C" int DualScreen_UsingBottom() {
    return 0;
}
extern "C" int DualScreen_ShowMap() {
    return 1;
}
extern "C" int DualScreen_IsAssigning() {
    return 0;
}
extern "C" void DualScreen_FilterPad(OSContPad*) {
}
extern "C" void DualScreen_BeginHud(struct PlayState*) {
}
extern "C" void DualScreen_Top(struct PlayState*) {
}
extern "C" void DualScreen_Bottom(struct PlayState*) {
}
extern "C" void DualScreen_EndHud(struct PlayState*) {
}
extern "C" void DualScreen_PreparePass(int) {
}
extern "C" void DualScreen_PublishFrame() {
}
#endif

void DrawDualScreenOptions() {
#if defined(__ANDROID__) || (defined(__IOS__) && !defined(__TVOS__))
    bool value = CVarGetInteger(CVAR_SETTING("DualScreen.Enabled"), 0);
    bool changed = ImGui::Checkbox("Enable Dual Screen", &value);
    if (changed)
        CVarSetInteger(CVAR_SETTING("DualScreen.Enabled"), value);
    ImGui::BeginDisabled(!value);
    bool topHud = CVarGetInteger(CVAR_SETTING("DualScreen.ShowTopHud"), 0);
    if (ImGui::Checkbox("Show HUD on top screen", &topHud)) {
        CVarSetInteger(CVAR_SETTING("DualScreen.ShowTopHud"), topHud);
        changed = true;
    }
    bool guide = CVarGetInteger(CVAR_SETTING("DualScreen.Guide"), 0);
    if (ImGui::Checkbox("Show Guide tab", &guide)) {
        CVarSetInteger(CVAR_SETTING("DualScreen.Guide"), guide);
        changed = true;
    }
    bool map = CVarGetInteger(CVAR_SETTING("DualScreen.LiveMap"), 1);
    if (ImGui::Checkbox("Show live map", &map)) {
        CVarSetInteger(CVAR_SETTING("DualScreen.LiveMap"), map);
        changed = true;
    }
    int shortcut = CVarGetInteger(CVAR_SETTING("DualScreen.ControllerShortcut"), 0);
    if (ImGui::Combo("Controller shortcut", &shortcut, "Menu / touch only\0L3\0")) {
        CVarSetInteger(CVAR_SETTING("DualScreen.ControllerShortcut"), shortcut);
        changed = true;
    }
    if (shortcut)
        ImGui::TextWrapped("L3 replaces its gameplay action while dual-screen mode is active. Leave this off to retain "
                           "L3 for Manual Jump.");
    ImGui::BeginDisabled(!surface || !Safe());
    if (ImGui::Button("Navigate Lower Screen")) {
        controllerFocus = true;
        focusRequest = true;
        menuFocusWaitFrames = 10;
        const auto gui = Ship::Context::GetRawInstance()->GetWindow()->GetGui();
        if (gui->GetMenu())
            gui->GetMenu()->Hide();
    }
    ImGui::EndDisabled();
    ImGui::TextWrapped("Touch Items to assign while playing, or choose Navigate Lower Screen "
                       "to pause and assign with the controller. A confirms; B goes back.");
    ImGui::TextWrapped("Supports Ocarina of Time and Master Quest.");
    ImGui::EndDisabled();
#ifdef __IOS__
    ImGui::TextWrapped(surface ? "Dashboard available on the open display."
                               : "Available on iPad and unfolded displays.");
#else
    ImGui::TextWrapped(surface ? "Lower display connected."
                               : "Waiting for a second display. The regular HUD stays available.");
#endif
    if (changed)
        Ship::Context::GetRawInstance()->GetWindow()->GetGui()->SaveConsoleVariablesNextFrame();
#endif
}
