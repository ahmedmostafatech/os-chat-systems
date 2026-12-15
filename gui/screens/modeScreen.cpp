#include "modeScreen.h"

#include "imgui.h"

bool ModeScreen::draw(const std::string& error)
{
    const ImVec2 space = ImGui::GetContentRegionAvail();
    const float width = 452.0f;
    const float height = 330.0f;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (space.x - width) * 0.5f);
    if (space.y > height) {
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (space.y - height) * 0.5f);
    }
    ImGui::BeginChild("Login", ImVec2(width, 0), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_Borders);
    ImGui::PushFont(nullptr, 26.0f);
    ImGui::TextUnformatted("OS Chat");
    ImGui::PopFont();
    ImGui::TextDisabled("Join a chat on this computer.");
    ImGui::Spacing();

    ImGui::SeparatorText("Chat system");
    ImGui::RadioButton("Shared Memory", true);
    ImGui::SameLine();
    ImGui::BeginDisabled();
    ImGui::RadioButton("Sockets (unavailable)", false);
    ImGui::EndDisabled();
    ImGui::Spacing();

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
    if (!error.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.62f, 0.55f, 1.0f));
        ImGui::TextWrapped("%s", error.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::EndChild();
    return join || enter;
}
