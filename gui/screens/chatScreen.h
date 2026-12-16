#pragma once

#include "common.h"

struct ChatState;

struct ChatScreen {
    enum class Action { None, Send, Disconnect };

    char draft[MAX_MSG_LEN]{};
    bool focusInput = true;

    Action draw(const ChatState& state, const char* username, const char* systemName);
};
