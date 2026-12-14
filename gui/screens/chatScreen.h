#pragma once

#include <string>
#include <vector>
#include "modeScreen.h"


struct ChatMessage {
    std::string sender;
    std::string text;
};



bool DrawChatScreen(
    ChatMode currentMode,
    std::vector<ChatMessage>& messages,
    std::string& outgoingMessage,
    bool& sendClicked
);