#pragma once

#include "ChatBackend.h"

#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

// Only the UI thread reads or changes the displayed session.
struct ChatState {
    bool connected = false;
    std::string error;
    std::vector<ChatMessage> messages;
    std::vector<std::string> users;
};

class ChatClient {
public:
    explicit ChatClient(std::unique_ptr<ChatBackend> backend);
    ~ChatClient();

    void setBackend(std::unique_ptr<ChatBackend> backend);
    void connect(const std::string& username,
                 const std::string& host = DEFAULT_HOST,
                 uint16_t port = DEFAULT_PORT);
    void send(const std::string& text);
    void disconnect();
    const ChatState& update();

private:
    struct Pending {
        std::vector<ChatMessage> messages;
        std::optional<std::vector<std::string>> users;
        std::string error;
        bool disconnected = false;
    };

    void bindCallbacks();

    ChatState state_;
    std::mutex mutex_;
    Pending pending_;
    std::unique_ptr<ChatBackend> backend_;
};
