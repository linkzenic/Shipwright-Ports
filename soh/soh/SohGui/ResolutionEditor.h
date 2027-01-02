#pragma once
#include <string>

namespace SohGui {
bool IsDroppingFrames();
void RegisterResolutionWidgets();
void DrawResolutionDimensions();
bool ShowCustomAspectRatioFields();
std::string CurrentInternalResolution();
void UpdateResolutionVars();
} // namespace SohGui
