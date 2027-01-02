#!/bin/sh
# Run from the project root after applying Android patches. Pass the ImGui source directory.
set -eu
src=${1:?expected imgui-src directory}
tmp=$(mktemp -d ./resume-test.XXXXXX)
cleanup() {
    if [ -f "$tmp/check" ]; then unlink "$tmp/check"; fi
    unlink "$tmp/dock.inc"
    rmdir "$tmp"
}
trap cleanup EXIT
sed -n '/const ImGuiViewport\* viewport = ImGui::GetMainViewport();/,/ImGui::DockSpace(dockId, .*NoDockingInCentralNode);/p' "${2:-libultraship/src/ship/window/gui/Gui.cpp}" > "$tmp/dock.inc"
"${CXX:-c++}" -std=c++17 -I"$src" -I"$tmp" tests/controller_hud/android_resume.cpp "$src"/imgui.cpp "$src"/imgui_draw.cpp "$src"/imgui_tables.cpp "$src"/imgui_widgets.cpp -o "$tmp/check"
"$tmp/check"
