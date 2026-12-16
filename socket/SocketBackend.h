#pragma once

#include "ChatBackend.h"

#include <memory>

// Configure callbacks before connecting. Callbacks must not throw. Incoming
// events and successful-session disconnection run on the receiver thread.
// Validation/connection errors can be reported by the calling thread.
class SocketBackend final : public ChatBackend {
public:
    SocketBackend();
    ~SocketBackend() override;
    SocketBackend(const SocketBackend&) = delete;
    SocketBackend& operator=(const SocketBackend&) = delete;

    bool connectToChat(const std::string& username,
                       const std::string& host = DEFAULT_HOST,
                       std::uint16_t port = DEFAULT_PORT) override;
    void sendMessage(const std::string& text) override;
    void disconnect() override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
