// Included by z_parameter.c to share the HUD texture helpers and ammo digits.
// The -1 slot represents the regular binding even when the list is reordered.
static QuickSelectState selector;
static int quickSlots[SLOT_BOTTLE_1 + 1], quickCount;
static int quickSlot = -1;
static u8 quickOriginal, quickAge, quickItem = ITEM_NONE;
static u32 quickTrigger;
static unsigned quickRecent[256], quickSerial;
static int quickSortRecent, quickSlide;

void QuickSelect_Reset(void) {
    selector = (QuickSelectState){ 0 };
    quickSlot = -1;
    quickItem = ITEM_NONE;
    quickCount = 0;
    memset(quickRecent, 0, sizeof(quickRecent));
    quickSortRecent = quickSerial = quickSlide = 0;
}

static int QuickSelect_Available(PlayState* play, int slot) {
    if (slot < 0 || slot >= SLOT_BOTTLE_1 || slot == SLOT_OCARINA) return 0;
    int item = gSaveContext.inventory.items[slot];
    if (item >= ITEM_BOTTLE || !CHECK_AGE_REQ_SLOT(slot)) return 0;
    switch (item) {
        case ITEM_ARROW_FIRE:
        case ITEM_ARROW_ICE:
        case ITEM_ARROW_LIGHT:
            return INV_CONTENT(ITEM_BOW) == ITEM_BOW && gSaveContext.isMagicAcquired;
        case ITEM_HOOKSHOT:
        case ITEM_LONGSHOT:
            return !play->interfaceCtx.restrictions.hookshot;
        case ITEM_FARORES_WIND:
            return gSaveContext.isMagicAcquired && !play->interfaceCtx.restrictions.farores;
        case ITEM_DINS_FIRE:
        case ITEM_NAYRUS_LOVE:
            return gSaveContext.isMagicAcquired && !play->interfaceCtx.restrictions.dinsNayrus;
        case ITEM_LENS:
            return gSaveContext.isMagicAcquired;
        default:
            return 1;
    }
}

static u8 QuickSelect_Resolve(int slot) {
    if (slot < 0) return gSaveContext.equips.buttonItems[3];
    int item = gSaveContext.inventory.items[slot];
    if (item == ITEM_ARROW_FIRE) return ITEM_BOW_ARROW_FIRE;
    if (item == ITEM_ARROW_ICE) return ITEM_BOW_ARROW_ICE;
    if (item == ITEM_ARROW_LIGHT) return ITEM_BOW_ARROW_LIGHT;
    return item;
}

u8 QuickSelect_Item(int button, u8 fallback) {
    return button == 3 && quickItem != ITEM_NONE && gSaveContext.buttonStatus[3] != BTN_DISABLED
               ? quickItem : fallback;
}

static unsigned QuickSelect_Type(int item) {
    switch (item) {
        case ITEM_BOW: case ITEM_SLINGSHOT: case ITEM_BOOMERANG:
        case ITEM_BOW_ARROW_FIRE: case ITEM_BOW_ARROW_ICE: case ITEM_BOW_ARROW_LIGHT: return 1;
        case ITEM_BOMB: case ITEM_BOMBCHU: case ITEM_NUT: return 2;
        case ITEM_DINS_FIRE: case ITEM_FARORES_WIND: case ITEM_NAYRUS_LOVE: return 3;
        case ITEM_NONE: return 5;
        default: return 4;
    }
}

static int QuickSelect_Order(int selected) {
    unsigned rank[SLOT_BOTTLE_1 + 1] = { 0 };
    for (int i = 0; i < quickCount; ++i) {
        int slot = quickSlots[i];
        int item = QuickSelect_Resolve(slot);
        rank[slot + 1] = quickSortRecent ? quickSerial - quickRecent[item] : QuickSelect_Type(item) * 256 + item;
    }
    return QuickSelect_Sort(quickSlots, quickCount, rank, selected);
}

static void QuickSelect_Sound(u16 sound) {
    Audio_PlaySfxGeneral(sound, &gSfxDefaultPos, 4, &gSfxDefaultFreqAndVolScale,
                         &gSfxDefaultFreqAndVolScale, &gSfxDefaultReverb);
}

static void QuickSelect_Mute(Input* input) {
    input->cur.button = input->press.button = input->rel.button = 0;
    input->cur.stick_x = input->cur.stick_y = input->rel.stick_x = input->rel.stick_y = 0;
    input->cur.right_stick_x = input->cur.right_stick_y = 0;
}

int QuickSelect_Update(PlayState* play) {
    int mode = CVarGetInteger(CVAR_REMAKE_QUICK, REMAKE_QUICK_AUTO);
    if (!RemakeMode_Active() || mode == REMAKE_QUICK_OFF) {
        QuickSelect_Reset();
        return 0;
    }
    Input* input = &play->state.input[0];
    Player* player = GET_PLAYER(play);
    u32 trigger = mode == REMAKE_QUICK_UP ? BTN_DUP : BTN_L;
    quickItem = ITEM_NONE;
    if (quickSlot >= 0 && (quickOriginal != gSaveContext.equips.buttonItems[3] ||
        quickAge != gSaveContext.linkAge || gSaveContext.inventory.items[quickSlot] == ITEM_NONE))
        quickSlot = -1;

    if (!player || play->pauseCtx.state || play->pauseCtx.debugState || play->gameOverCtx.state ||
        gSaveContext.gameMode != GAMEMODE_NORMAL || gSaveContext.minigameState || play->shootingGalleryStatus ||
        play->bombchuBowlingStatus || play->transitionMode || play->transitionTrigger || play->interfaceCtx.restrictions.all ||
        play->msgCtx.msgMode != MSGMODE_NONE || Play_InCsMode(play) || DualScreen_IsAssigning() ||
        (player->stateFlags1 & (PLAYER_STATE1_DEAD | PLAYER_STATE1_ON_HORSE | PLAYER_STATE1_IN_WATER)) ||
        (player->stateFlags2 & PLAYER_STATE2_OCARINA_PLAYING) || BombArrows_IsButtonBombArrow(3)) {
        selector = (QuickSelectState){ 0 };
        return 0;
    }
    if (QuickSelect_Available(play, quickSlot)) quickItem = QuickSelect_Resolve(quickSlot);
    if (selector.draining) {
        selector.draining = (input->cur.button & (trigger | BTN_B | BTN_DDOWN | BTN_DLEFT | BTN_DRIGHT | BTN_CLEFT |
            BTN_CRIGHT | BTN_CUP | BTN_CDOWN)) || abs(input->cur.stick_x) > 30 || abs(input->cur.right_stick_x) > 30;
        if (selector.draining) QuickSelect_Mute(input);
        return 0;
    }
    if (!selector.ticks && !(input->press.button & trigger)) return 0;
    if (QuickSelect_InputBlocked(!selector.ticks) || (player->stateFlags1 & (PLAYER_STATE1_CARRYING_ACTOR | PLAYER_STATE1_USING_BOOMERANG)) ||
        (input->cur.button & (BTN_CLEFT | BTN_CDOWN | BTN_CRIGHT | BTN_B | BTN_R | BTN_Z) && !selector.open) ||
        (selector.ticks && trigger != quickTrigger)) {
        selector = (QuickSelectState){ 0 };
        return 0;
    }
    quickTrigger = trigger;
    int start = 0;
    if (!selector.ticks) {
        quickCount = 1;
        quickSlots[0] = -1;
        for (int i = 0; i < SLOT_BOTTLE_1; ++i) {
            if (QuickSelect_Available(play, i) && QuickSelect_Resolve(i) != gSaveContext.equips.buttonItems[3])
                quickSlots[quickCount++] = i;
        }
        if (quickCount == 1) return 0;
        start = QuickSelect_Order(quickItem == ITEM_NONE ? -1 : quickSlot);
        selector.cursor = start;
        quickSlide = 0;
    }
    start = selector.cursor;
    int wasOpen = selector.open;
    int x = abs(input->cur.stick_x) > 30 ? input->cur.stick_x : input->cur.right_stick_x;
    int direction = input->cur.button & BTN_DLEFT ? -1 : input->cur.button & BTN_DRIGHT ? 1 :
                    x < -38 ? -1 : x > 38 ? 1 : 0;
    int action = QuickSelect_Step(&selector, input->press.button & trigger, input->cur.button & trigger,
                                  input->press.button & (BTN_B | BTN_START), direction, quickCount, start);
    if (action == QS_WAIT) {
        input->cur.button &= ~trigger;
        input->press.button &= ~trigger;
        return 0;
    }
    if (action == QS_TAP) {
        input->cur.button |= trigger;
        input->press.button |= trigger;
        input->rel.button &= ~trigger;
        return 0;
    }
    if (action == QS_CAPTURE) {
        quickSlide /= 3;
        if (wasOpen && (input->press.button & BTN_DDOWN)) {
            quickSortRecent = !quickSortRecent;
            selector.cursor = QuickSelect_Order(quickSlots[start]);
            quickSlide = 0;
            QuickSelect_Sound(NA_SE_SY_DECIDE);
        } else if (selector.cursor != start) {
            quickSlide = direction * 40;
            QuickSelect_Sound(NA_SE_SY_CURSOR);
        } else if (!wasOpen) {
            QuickSelect_Sound(NA_SE_SY_CURSOR);
        }
    } else if (action == QS_CANCEL && wasOpen) {
        QuickSelect_Sound(NA_SE_SY_CANCEL);
    } else if (action == QS_COMMIT) {
        quickSlot = quickSlots[selector.cursor];
        quickOriginal = gSaveContext.equips.buttonItems[3];
        quickAge = gSaveContext.linkAge;
        quickItem = QuickSelect_Available(play, quickSlot) ? QuickSelect_Resolve(quickSlot) : ITEM_NONE;
        quickRecent[QuickSelect_Resolve(quickSlot)] = ++quickSerial;
        QuickSelect_Sound(NA_SE_SY_DECIDE);
    }
    QuickSelect_Mute(input);
    return action == QS_CAPTURE;
}

static int QuickSelect_Ammo(int item) {
    if (item >= ITEM_BOW_ARROW_FIRE && item <= ITEM_BOW_ARROW_LIGHT) item = ITEM_BOW;
    switch (item) {
        case ITEM_STICK: case ITEM_NUT: case ITEM_BOMB: case ITEM_BOW:
        case ITEM_SLINGSHOT: case ITEM_BOMBCHU: case ITEM_BEAN:
            return CLAMP(AMMO(item), 0, 99);
        default: return -1;
    }
}

static int QuickSelect_Full(int item, int ammo) {
    if (item >= ITEM_BOW_ARROW_FIRE && item <= ITEM_BOW_ARROW_LIGHT) item = ITEM_BOW;
    switch (item) {
        case ITEM_BOW: return ammo == CUR_CAPACITY(UPG_QUIVER);
        case ITEM_BOMB: return ammo == CUR_CAPACITY(UPG_BOMB_BAG);
        case ITEM_SLINGSHOT: return ammo == CUR_CAPACITY(UPG_BULLET_BAG);
        case ITEM_STICK: return ammo == CUR_CAPACITY(UPG_STICKS);
        case ITEM_NUT: return ammo == CUR_CAPACITY(UPG_NUTS);
        case ITEM_BOMBCHU: return ammo == 50;
        case ITEM_BEAN: return ammo == 15;
        default: return 0;
    }
}

static Gfx* QuickSelect_Image(Gfx* gfx, const void* art, int center, int size, int alpha) {
    gDPPipeSync(gfx++);
    gDPSetCombineMode(gfx++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);
    gDPSetPrimColor(gfx++, 0, 0, 255, 255, 255, alpha);
    gDPLoadTextureBlock(gfx++, art, G_IM_FMT_RGBA, G_IM_SIZ_32b, 32, 32,
                        0, G_TX_CLAMP, G_TX_CLAMP, 0, 0, 0, 0);
    int x = center - size * 2, y = QS_CENTER_Y * 4 - size * 2;
    gSPWideTextureRectangle(gfx++, x, y, x + size * 4, y + size * 4,
                            G_TX_RENDERTILE, 0, 0, (32 << 10) / size, (32 << 10) / size);
    return gfx;
}

void QuickSelect_Draw(PlayState* play) {
    if (!selector.open) return;
    int left = OTRGetRectDimensionFromLeftEdge(0), right = OTRGetRectDimensionFromRightEdge(320);
    int scale = CLAMP(CVarGetInteger(CVAR_REMAKE_QUICK_SIZE, 100), QS_MIN_SIZE, QS_MAX_SIZE);
    int palette = CVarGetInteger(CVAR_REMAKE_QUICK_COLOR, 0);
    int pitch = QuickSelect_Scale(QuickSelect_Pitch(right - left), scale);
    int tile = QuickSelect_Scale(QS_TILE, scale);
    int digit = QuickSelect_Scale(8, scale);
    int ammoY = QS_CENTER_Y + QuickSelect_Scale(7, scale);
    int step = (8 << 10) / digit;
    int active = QuickSelect_Item(3, gSaveContext.equips.buttonItems[3]);
    OPEN_DISPS(play->state.gfxCtx);
    Gfx_SetupDL_39Overlay(play->state.gfxCtx);
    gDPPipeSync(OVERLAY_DISP++);
    gDPSetCombineMode(OVERLAY_DISP++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
    gDPSetPrimColor(OVERLAY_DISP++, 0, 0, 3, 12, 27, 110);
    gDPFillWideRectangle(OVERLAY_DISP++, left, 0, right, 240);
    gDPSetTextureFilter(OVERLAY_DISP++, G_TF_BILERP);
    // Keep the cursor fixed. For small inventories never show duplicate items.
    int radius = (right - left) / (2 * pitch) + 1;
    int first = -MIN(radius, (quickCount - 1) / 2);
    int last = MIN(radius, quickCount / 2);
    for (int i = first; i <= last; ++i) {
        int index = QuickSelect_Index(selector.cursor, i, quickCount);
        int item = QuickSelect_Resolve(quickSlots[index]);
        int center = 640 + i * pitch * 4 + QuickSelect_Scale(quickSlide, scale);
        int cx = (center + 2) / 4;
        int alpha = CLAMP((right - left) / 2 + tile / 8 - abs(cx - 160), 0, tile) * 255 / tile;
        if (!alpha) continue;
        OVERLAY_DISP = QuickSelect_Image(OVERLAY_DISP, QuickSelect_Tile(item == active && item != ITEM_NONE, palette),
                                        center, tile, alpha);
        if (item >= ARRAY_COUNT(gItemIcons) || !gItemIcons[item]) {
            gDPPipeSync(OVERLAY_DISP++);
            gDPSetCombineMode(OVERLAY_DISP++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
            gDPSetPrimColor(OVERLAY_DISP++, 0, 0, 245, 236, 196, alpha);
            int dash = QuickSelect_Scale(5, scale);
            gDPFillWideRectangle(OVERLAY_DISP++, cx - dash, QS_CENTER_Y - 1, cx + dash, QS_CENTER_Y + 1);
            continue;
        }
        OVERLAY_DISP = QuickSelect_Image(OVERLAY_DISP, gItemIcons[item], center, QuickSelect_Scale(i ? 29 : 31, scale), alpha);
        int ammo = QuickSelect_Ammo(item);
        if (ammo >= 0) {
            gDPPipeSync(OVERLAY_DISP++);
            int full = ammo > 0 && QuickSelect_Full(item, ammo);
            gDPSetPrimColor(OVERLAY_DISP++, 0, 0, full ? 120 : 255, ammo ? 255 : 112, full ? 0 : ammo ? 255 : 112, alpha);
            if (ammo >= 10)
                OVERLAY_DISP = Gfx_TextureIA8(OVERLAY_DISP, (void*)_gAmmoDigit0Tex[ammo / 10], 8, 8,
                                              cx + 1, ammoY, digit, digit, step, step);
            OVERLAY_DISP = Gfx_TextureIA8(OVERLAY_DISP, (void*)_gAmmoDigit0Tex[ammo % 10], 8, 8,
                                          cx + QuickSelect_Scale(7, scale), ammoY, digit, digit, step, step);
        }
    }
    QuickSelect_DrawFrame(play, selector.cursor, quickCount, quickSortRecent, pitch, scale);
    void* name = KaleidoScope_QuickItemName(QuickSelect_Resolve(quickSlots[selector.cursor]));
    if (name) {
        gDPPipeSync(OVERLAY_DISP++);
        gDPSetCombineMode(OVERLAY_DISP++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);
        gDPSetPrimColor(OVERLAY_DISP++, 0, 0, 255, 250, 218, 255);
        gDPLoadTextureBlock_4b(OVERLAY_DISP++, name, G_IM_FMT_IA, 128, 16, 0, G_TX_CLAMP, G_TX_CLAMP, 0, 0, 0, 0);
        int nameY = QS_CENTER_Y + QuickSelect_Scale(47, scale);
        int halfHeight = QuickSelect_Scale(32, scale);
        int nameStep = (32 << 10) / halfHeight;
        gSPWideTextureRectangle(OVERLAY_DISP++, 640 - halfHeight*8, nameY*4 - halfHeight,
                                640 + halfHeight*8, nameY*4 + halfHeight, G_TX_RENDERTILE, 0, 0, nameStep, nameStep);
    }
    gDPPipeSync(OVERLAY_DISP++);
    CLOSE_DISPS(play->state.gfxCtx);
}
