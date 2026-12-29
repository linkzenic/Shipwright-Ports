#pragma once
#include <string>

namespace SohGui {
bool IsDroppingFrames();
void RegisterResolutionWidgets();
void DrawResolutionDimensions();
std::string CurrentInternalResolution();
void UpdateResolutionVars();
} // namespace SohGui
