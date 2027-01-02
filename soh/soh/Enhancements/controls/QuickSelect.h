#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
struct PlayState;
void QuickSelect_Reset(void);
int QuickSelect_Update(struct PlayState* play);
void QuickSelect_Draw(struct PlayState* play);
const char* QuickSelect_Tile(int equipped, int palette);
void QuickSelect_DrawFrame(struct PlayState* play, int index, int count, int recent, int pitch, int scale);
void* KaleidoScope_QuickItemName(int item);
enum { QS_CENTER_Y = 113, QS_TILE = 32 };
enum { QS_MIN_SIZE = 75, QS_MAX_SIZE = 125 };
static inline int QuickSelect_Scale(int value, int scale) {
    return (value * scale + (value < 0 ? -50 : 50)) / 100;
}
static inline int QuickSelect_Pitch(int viewportWidth) {
    return viewportWidth < 360 ? 44 : 51;
}
static inline int QuickSelect_Index(int cursor, int offset, int count) {
    return (cursor + offset + count) % count;
}
uint8_t QuickSelect_Item(int button, uint8_t fallback);
int QuickSelect_InputBlocked(int starting);
#ifdef __cplusplus
}
#endif
