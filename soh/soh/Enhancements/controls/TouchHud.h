#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
int TouchHud_WindowIcon(int slot, const void* texture, int alpha, int color, float width, float height, float dx, float dy);
void TouchHud_DrawWindowIcons(void);
int TouchHud_IsActive(void);
int TouchHud_SwapCorners(void);
void TouchHud_WalletOrigin(int16_t* x, int16_t* y);
int16_t TouchHud_MinimapShift(int16_t originalX);
int TouchHud_RegularHudVisible(void);
void TouchHud_SetRegularHudVisible(int visible);
int TouchHud_ItemHidden(int slot);
int TouchHud_ItemRect(int slot, int16_t* x, int16_t* y, int16_t* size);
void TouchHud_MarkContent(int slot);
int TouchHud_MapPressed(void);
int TouchHud_NaviUtilityIcon(void);
int TouchHud_NaviPressed(void);
uint32_t TouchHud_Buttons(void);
void TouchHud_Stick(int8_t* x, int8_t* y);
int TouchHud_SetRightStick(int x, int y);
uint32_t TouchHud_RightStick(int8_t* x, int8_t* y);
// Platform-neutral interface used by Android JNI and the native Apple overlay.
int TouchHud_GetState(void);
#if defined(__ANDROID__) || (defined(__IOS__) && !defined(__TVOS__))
int TouchHud_GetStyle(void);
void TouchHud_TakeSwipe(float* x, float* y);
#endif
int TouchHud_GetBindings(int style, int32_t* bindings, int count);
void TouchHud_SetButton(uint32_t mask, int down);
void TouchHud_SetStick(int x, int y);
void TouchHud_Reset(void);
void TouchHud_SetLayout(const float* values, int count, int visible, int useNaviIcon);
#ifdef __cplusplus
}
#endif
