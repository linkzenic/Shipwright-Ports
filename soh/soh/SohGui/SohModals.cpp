#include "SohModals.h"
#include "MobileDialog.h"
#include "soh/OTRGlobals.h"
#include <imgui.h>
#include <ship/window/Window.h>
#include <vector>
#include <string>
#include "UIWidgets.hpp"
#include "SohGui.hpp"
#ifdef __TVOS__
#include "ios/SOHTVOSSettingsMenu.h"
#endif

extern "C" PlayState* gPlayState;
struct SohModal {
    std::string title_;
    std::string message_;
    std::string button1_;
    std::string button2_;
    std::function<void()> button1callback_;
    std::function<void()> button2callback_;
};
std::vector<SohModal> modals;

bool closePopup = false;

void SohModalWindow::Draw() {
#ifdef __TVOS__
    if (!IsVisible() && modals.empty()) {
        return;
    }
#else
    if (!IsVisible()) {
        return;
    }
#endif
    DrawElement();
    // Sync up the IsVisible flag if it was changed by ImGui
    SyncVisibilityConsoleVariable();
}

void SohModalWindow::DrawElement() {
#ifdef __TVOS__
    static std::string sActiveModalKey;
    if (modals.empty()) {
        if (!sActiveModalKey.empty()) {
            sActiveModalKey.clear();
            SOHTVOSModal_Hide();
        }
        SOHTVOSSettings_SyncInputBlock();
        closePopup = false;
        return;
    }
    if (closePopup) {
        modals.erase(modals.begin());
        closePopup = false;
        sActiveModalKey.clear();
        if (modals.empty()) {
            SOHTVOSModal_Hide();
            return;
        }
    }
    SohModal curModal = modals.at(0);
    std::string modalKey = curModal.title_ + "\x1f" + curModal.message_ + "\x1f" + curModal.button1_ + "\x1f" + curModal.button2_;
    if (modalKey != sActiveModalKey) {
        sActiveModalKey = modalKey;
        SOHTVOSModal_Show(curModal.title_.c_str(), curModal.message_.c_str(), curModal.button1_.c_str(),
                          curModal.button2_.c_str());
    }
    SOHTVOSSettings_SyncInputBlock();
    int decision = SOHTVOSModal_PollDecision();
    if (decision != 0) {
        sActiveModalKey.clear();
        modals.erase(modals.begin());
        if (modals.empty()) {
            SOHTVOSModal_Hide();
        }
        if (decision == 1) {
            if (curModal.button1callback_ != nullptr) {
                curModal.button1callback_();
            }
        } else {
            if (curModal.button2callback_ != nullptr) {
                curModal.button2callback_();
            }
        }
    }
    return;
#endif
    if (modals.size() > 0) {
        SohModal curModal = modals.at(0);
        if (!ImGui::IsPopupOpen(curModal.title_.c_str())) {
            ImGui::OpenPopup(curModal.title_.c_str());
        }
        if (closePopup) {
            ImGui::CloseCurrentPopup();
            modals.erase(modals.begin());
            closePopup = false;
        }
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
#if defined(__ANDROID__) || (defined(__IOS__) && !defined(__TVOS__))
        SohGui::MobileDialog mobile(OTRGlobals::Instance->fontStandardLargest);
#endif
        if (ImGui::BeginPopupModal(curModal.title_.c_str(), NULL,
                                   ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoResize |
                                       ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                                       ImGuiWindowFlags_NoSavedSettings)) {
            ImVec2 buttonSize;
            bool inlineButtons = true;
#if defined(__ANDROID__) || (defined(__IOS__) && !defined(__TVOS__))
            mobile.drawBackdrop();
            const float width = ImGui::GetContentRegionAvail().x;
            const float unit = ImGui::GetFontSize();
            const float half = (width - ImGui::GetStyle().ItemSpacing.x) / 2;
            inlineButtons = std::max(ImGui::CalcTextSize(curModal.button1_.c_str()).x,
                                     ImGui::CalcTextSize(curModal.button2_.c_str()).x) + unit < half;
            buttonSize = ImVec2(curModal.button2_.empty() || !inlineButtons ? width : half, unit * 2.6f);
            // Keep actions visible even when an error includes a long file path.
            float height = std::min(ImGui::CalcTextSize(curModal.message_.c_str(), nullptr, false, width).y + 2,
                                    ImGui::GetMainViewport()->WorkSize.y * 0.36f);
            ImGui::BeginChild("##message", ImVec2(width, height), ImGuiChildFlags_None, ImGuiWindowFlags_NoNavInputs);
            ImGui::TextWrapped("%s", curModal.message_.c_str());
            ImGui::EndChild();
#else
            ImGui::Text("%s", curModal.message_.c_str());
            UIWidgets::PushStyleButton(THEME_COLOR);
#endif
            if (ImGui::Button(curModal.button1_.c_str(), buttonSize)) {
                if (curModal.button1callback_ != nullptr) {
                    curModal.button1callback_();
                }
                ImGui::CloseCurrentPopup();
                modals.erase(modals.begin());
            }
            if (curModal.button2_ != "") {
                if (inlineButtons) ImGui::SameLine();
                if (ImGui::Button(curModal.button2_.c_str(), buttonSize)) {
                    if (curModal.button2callback_ != nullptr) {
                        curModal.button2callback_();
                    }
                    ImGui::CloseCurrentPopup();
                    modals.erase(modals.begin());
                }
            }
#if !defined(__ANDROID__) && (!defined(__IOS__) || defined(__TVOS__))
            UIWidgets::PopStyleButton();
#endif
            ImGui::EndPopup();
        }
    }
}

void SohModalWindow::RegisterPopup(std::string title, std::string message, std::string button1, std::string button2,
                                   std::function<void()> button1callback, std::function<void()> button2callback) {
    modals.push_back({ title, message, button1, button2, button1callback, button2callback });
}

size_t SohModalWindow::PopupsQueued() {
    return modals.size();
}

bool SohModalWindow::IsPopupOpen(std::string title) {
    return !modals.empty() && modals.at(0).title_ == title;
}

void SohModalWindow::DismissPopup() {
    closePopup = true;
}
