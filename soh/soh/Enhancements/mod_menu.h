#pragma once

#include <ship/window/gui/GuiWindow.h>
#include <string>
#include <vector>

#ifdef __cplusplus
class ModMenuWindow : public Ship::GuiWindow {
  public:
    using GuiWindow::GuiWindow;

    void InitElement() override;
    void DrawElement() override;
    void UpdateElement() override{};
};

void ModMenu_Refresh();
const std::vector<std::string>& ModMenu_GetEnabled();
const std::vector<std::string>& ModMenu_GetDisabled();
void ModMenu_SetEnabled(const std::string& file, bool enabled);
void ModMenu_MoveEnabled(const std::string& file, int delta);
#endif