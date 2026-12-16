#include "modeScreen.h"

#include "imgui.h"

#include <algorithm>
#include <cstdio>

ModeScreen::ModeScreen()
{
    std::snprintf(host, sizeof(host), "%s", DEFAULT_HOST);
}

bool ModeScreen::draw(const std::string& error)
{
    const ImVec2 space = ImGui::GetContentRegionAvail();
    const float width = std::min(452.0f, space.x);
    const float height = mode == Mode::Sockets ? 390.0f : 330.0f;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (space.x - width) * 0.5f);
    if (space.y > height) {
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (space.y - height) * 0.5f);
    }
    ImGui::BeginChild("Login", ImVec2(width, 0), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_Borders);
    ImGui::PushFont(nullptr, 26.0f);
    ImGui::TextUnformatted("OS Chat");
    ImGui::PopFont();
    ImGui::TextDisabled(mode == Mode::Sockets ? "Join a chat server." : "Join a chat on this computer.");
    ImGui::Spacing();

    ImGui::SeparatorText("Chat system");
    if (ImGui::RadioButton("Shared Memory", mode == Mode::SharedMemory)) {
        mode = Mode::SharedMemory;
        inputError_.clear();
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("Sockets", mode == Mode::Sockets)) {
        mode = Mode::Sockets;
        inputError_.clear();
    }
    ImGui::Spacing();

    if (mode == Mode::Sockets) {
        const float portWidth = 100.0f;
        const float gap = ImGui::GetStyle().ItemSpacing.x;
        const float hostWidth = ImGui::GetContentRegionAvail().x - gap - portWidth;
        const float startX = ImGui::GetCursorPosX();
        ImGui::TextUnformatted("Server host");
        ImGui::SameLine(startX + hostWidth + gap);
        ImGui::TextUnformatted("Port");
        ImGui::SetNextItemWidth(hostWidth);
        if (ImGui::InputText("##Host", host, sizeof(host))) {
            inputError_.clear();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(portWidth);
        if (ImGui::InputInt("##Port", &port, 0, 0)) {
            inputError_.clear();
        }
    }

    ImGui::TextUnformatted("Username");
    ImGui::SetNextItemWidth(-1.0f);
    if (focusInput) {
        ImGui::SetKeyboardFocusHere();
    }
    const bool enter = ImGui::InputTextWithHint("##Username", "Enter your name", username,
                                                sizeof(username), ImGuiInputTextFlags_EnterReturnsTrue |
                                                                  ImGuiInputTextFlags_AutoSelectAll);
    const bool join = ImGui::Button("Join chat", ImVec2(-1.0f, 38.0f));
    focusInput = join || enter;
    if ((join || enter) && mode == Mode::Sockets) {
        if (std::string(host).find_first_not_of(" \t\r\n") == std::string::npos) {
            inputError_ = "Enter a server host.";
        } else if (port < 1 || port > 65535) {
            inputError_ = "Enter a port from 1 to 65535.";
        }
    }
    const auto& displayedError = inputError_.empty() ? error : inputError_;
    if (!displayedError.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.62f, 0.55f, 1.0f));
        ImGui::TextWrapped("%s", displayedError.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::EndChild();
    return (join || enter) && inputError_.empty();
}
