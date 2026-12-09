#pragma once

#include "ChatBackend.h"

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

// Adapt the shared-memory session API to the common chat backend interface.
// Call lifecycle methods on one control thread. Set callbacks before connecting
// and keep them alive until disconnect() returns. Queue reader events to the UI.
class SharedMemBackend : public ChatBackend {
public:
    ~SharedMemBackend() override;

    bool connectToChat(const std::string& username,
                       const std::string& host = DEFAULT_HOST,
                       uint16_t port = DEFAULT_PORT) override;
    void sendMessage(const std::string& text) override;
    void disconnect() override;

private:
    void readerLoop();

    std::atomic<bool> running_{false};
    std::thread reader_thread_;
    std::vector<std::string> last_users_; // Owned by the reader while it runs.
};
