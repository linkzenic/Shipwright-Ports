#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <libultraship/libultra/controller.h>
#ifdef __cplusplus
extern "C" {
#endif
struct PlayState;
int DualScreen_HudTarget(void);
int DualScreen_MirrorHud(void);
int DualScreen_UsingBottom(void);
int DualScreen_HidesWorldHud(void);
void DualScreen_DrawMap(struct PlayState* play);
int DualScreen_ShowMap(void);
int DualScreen_IsAssigning(void);
void DualScreen_FilterPad(OSContPad* pad);
void DualScreen_BeginHud(struct PlayState* play);
void DualScreen_Top(struct PlayState* play);
void DualScreen_Bottom(struct PlayState* play);
void DualScreen_EndHud(struct PlayState* play);
void DualScreen_PreparePass(int finalPass);
void DualScreen_PublishFrame(void);
#if defined(__ANDROID__) || (defined(__IOS__) && !defined(__TVOS__))
#if defined(__IOS__) && !defined(__TVOS__)
void DualScreen_ReadDashboard(int32_t* state, int32_t* frame, int lastFrame, char* title, size_t capacity);
void SOHDuoStartDashboard(void);
#endif
void DualScreen_SetSurface(bool ready);
void DualScreen_SetFocus(bool value, bool controller);
void DualScreen_SetFloor(int slot);
void DualScreen_SetPage(int page);
void DualScreen_SetRotate(int delta);
void DualScreen_SetGear(int cell, int scene);
void DualScreen_SetAssign(int slot, int button, int scene);
#endif
#ifdef __cplusplus
}
void DrawDualScreenOptions();
#endif
