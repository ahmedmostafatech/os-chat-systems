#include "chatScreen.h"

#include "../chatClient.h"
#include "imgui.h"

#include <cstring>
#include <ctime>

namespace {

void drawMessage(const ChatMessage& message)
{
    const auto timestamp = static_cast<std::time_t>(message.timestamp);
    char time[6] = "--:--";
    if (const auto* local = std::localtime(&timestamp)) {
        std::strftime(time, sizeof(time), "%H:%M", local);
    }

    ImGui::TextDisabled("%s", time);
    ImGui::SameLine();
    if (std::strcmp(message.sender, "System") == 0) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("%s", message.text);
        ImGui::PopStyleColor();
    } else {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.42f, 0.88f, 0.81f, 1.0f));
        ImGui::TextWrapped("%s", message.sender);
        ImGui::PopStyleColor();
        ImGui::TextWrapped("%s", message.text);
    }
    ImGui::Spacing();
}

} // namespace

ChatScreen::Action ChatScreen::draw(const ChatState& state, const char* username, const char* systemName)
{
    ImGui::AlignTextToFramePadding();
    ImGui::Text("OS Chat    /    %s", systemName);
    ImGui::SameLine(ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x - 120);
    if (ImGui::Button("Disconnect", ImVec2(120, 0))) {
        return Action::Disconnect;
    }

    const float footer = ImGui::GetFrameHeightWithSpacing();
    const float sidebar = 198.0f;
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    ImGui::BeginChild("Messages", ImVec2(-sidebar - gap, -footer), ImGuiChildFlags_Borders);
    const bool atBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1.0f;
    for (const auto& message : state.messages) {
        drawMessage(message);
    }
    if (atBottom && !state.messages.empty()) {
        ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();

    ImGui::SameLine();
    ImGui::BeginChild("Users", ImVec2(0, -footer), ImGuiChildFlags_Borders);
    ImGui::Text("Online (%zu)", state.users.size());
    ImGui::Separator();
    for (const auto& user : state.users) {
        ImGui::TextWrapped("%s%s", user.c_str(), user == username ? " (you)" : "");
    }
    ImGui::EndChild();

    const float buttonWidth = 90.0f;
    ImGui::SetNextItemWidth(-buttonWidth - gap);
    if (focusInput) {
        ImGui::SetKeyboardFocusHere();
        focusInput = false;
    }
    const bool enter = ImGui::InputTextWithHint("##Message", "Type a message", draft, sizeof(draft),
                                                ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if (ImGui::Button("Send", ImVec2(buttonWidth, 0)) || enter) {
        focusInput = true;
        if (draft[0] != '\0') {
            return Action::Send;
        }
    }
    return Action::None;
}
