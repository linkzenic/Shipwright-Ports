#pragma once

#ifdef __TVOS__
#ifdef __cplusplus
namespace Ship {
class Menu;
}

void SOHTVOSSettings_SetMenu(Ship::Menu* menu);
void SOHTVOSSettings_SetOpen(bool open);
bool SOHTVOSSettings_IsOpen(void);
bool SOHTVOSSettings_IsCapturingInput(void);
bool SOHTVOSSettings_ShouldUseClassicMenu(void);
void SOHTVOSSettings_SetClassicMenu(bool classic);
bool SOHTVOSSettings_ConsumeCloseRequest(void);
bool SOHTVOSSettings_ConsumeClassicMenuRequest(void);

// Native 10-foot Apple TV modal / error dialog (replaces tiny ImGui modals on tvOS)
void SOHTVOSModal_Show(const char* title, const char* message, const char* button1, const char* button2);
void SOHTVOSModal_Hide(void);
bool SOHTVOSModal_IsOpen(void);
// Returns 0 while open, 1 if button1 was chosen, 2 if button2 (or dismiss/B) was chosen.
int SOHTVOSModal_PollDecision(void);
// Synchronizes ControlDeck game-input blocking (including brief button-release guard after close).
void SOHTVOSSettings_SyncInputBlock(void);
#endif
#endif
