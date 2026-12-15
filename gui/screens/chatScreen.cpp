#include "chatScreen.h"
#include "imgui.h"
#include <cstring>

bool DrawChatScreen(
    ChatMode currentMode,
    std::vector<ChatMessage>& messages,
    std::string& outgoingMessage,
    bool& sendClicked
) {
    bool stayOnChat = true;
    sendClicked = false;

    ImGui::Begin("OS Chat System - Chat");

   
    const char* modeLabel = (currentMode == ChatMode::Sockets)
        ? "Mode: System A - Sockets"
        : "Mode: System B - Shared Memory";
    ImGui::Text("%s", modeLabel);
    ImGui::SameLine();
    if (ImGui::Button("Back to Mode Select")) {
        stayOnChat = false;
    }

    ImGui::Separator();

    
    float footerHeight = ImGui::GetFrameHeightWithSpacing() + 10.0f;
    ImGui::BeginChild("MessagesRegion", ImVec2(0, -footerHeight), true);
    for (const auto& msg : messages) {
        ImGui::Text("[%s]: %s", msg.sender.c_str(), msg.text.c_str());
    }
    ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();
     
    char inputBuf[512];
    std::strncpy(inputBuf, outgoingMessage.c_str(), sizeof(inputBuf));
    inputBuf[sizeof(inputBuf) - 1] = '\0';

    bool enterPressed = ImGui::InputText(
        "##MessageInput",
        inputBuf,
        sizeof(inputBuf),
        ImGuiInputTextFlags_EnterReturnsTrue
    );
    outgoingMessage = inputBuf;

    ImGui::SameLine();
    if (ImGui::Button("Send") || enterPressed) {
        if (!outgoingMessage.empty()) {
            sendClicked = true;
        }
    }

    ImGui::End();
    return stayOnChat;
}