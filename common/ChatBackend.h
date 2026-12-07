#pragma once

#include "common.h"
#include <functional>
#include <string>
#include <vector>

class ChatBackend {
public:
    virtual ~ChatBackend() = default;

    // Lifecycle & actions called by the GUI
    virtual bool connectToChat(const std::string& username,
                               const std::string& host = DEFAULT_HOST,
                               uint16_t port = DEFAULT_PORT) = 0;
    virtual void sendMessage(const std::string& text) = 0;
    virtual void disconnect() = 0;

    // Callbacks triggered by background threads -> GUI must marshal to UI thread
    std::function<void(const ChatMessage&)>               onMessageReceived;
    std::function<void(const std::vector<std::string>&)>  onUsersUpdated;
    std::function<void(const std::string&)>               onError;
    std::function<void()>                                 onDisconnected;
};

