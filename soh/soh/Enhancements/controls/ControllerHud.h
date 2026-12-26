#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
struct PlayState;
int ControllerHud_IsActive(void);
const char* ControllerHud_SlotLabel(int slot);
int ControllerHud_DpadEquipsEnabled(void);
int ControllerHud_RestorationUtilities(void);
int ControllerHud_CompactMagicBar(void);
int ControllerHud_OcarinaSlot(void);
int ControllerHud_ItemHidden(int slot);
int ControllerHud_MirrorItem(int slot);
void ControllerHud_DrawMagicBorder(struct PlayState* play, int x, int y, int width, int r, int g, int b, int alpha);
void ControllerHud_DrawMagicFill(struct PlayState* play, int x, int y, int width, int r, int g, int b, int alpha,
                                 float amount);
uint16_t ControllerHud_AssignableDpadButtons(void);
uint8_t ControllerHud_EffectiveItem(int slot, uint8_t original, int forUse);
int ControllerHud_PlateRect(int slot, int16_t* x, int16_t* y, int16_t* size);
int ControllerHud_ItemRect(int slot, int16_t* x, int16_t* y, int16_t* size);
int ControllerHud_ItemQuarterRect(int slot, int16_t* x, int16_t* y, int16_t* size);
void ControllerHud_DrawButtons(struct PlayState* play);
void ControllerHud_DrawAction(struct PlayState* play, void* texture);
void ControllerHud_DrawBAction(struct PlayState* play, void* texture);
int ControllerHud_DrawDpad(struct PlayState* play, int16_t alpha);
int ControllerHud_DrawNavi(struct PlayState* play, int16_t alpha, void* label);
int ControllerHud_DrawAmmo(struct PlayState* play, int slot, void* tens, void* ones);
int ControllerHud_HideDpadRight(void);
uint32_t ControllerHud_MapButtons(uint32_t buttons);
int ControllerHud_NaviPressed(void);
#ifdef __cplusplus
}
void DrawControllerHudOptions();
#endif
