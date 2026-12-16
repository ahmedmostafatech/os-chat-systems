#include "chatClient.h"

#include <stdexcept>
#include <utility>

ChatClient::ChatClient(std::unique_ptr<ChatBackend> backend)
    : backend_(std::move(backend))
{
    if (!backend_) {
        throw std::invalid_argument("A chat backend is required.");
    }
    bindCallbacks();
}

void ChatClient::bindCallbacks()
{
    backend_->onMessageReceived = [this](const ChatMessage& message) {
        std::lock_guard<std::mutex> lock(mutex_);
        pending_.messages.push_back(message);
    };
    backend_->onUsersUpdated = [this](const std::vector<std::string>& users) {
        std::lock_guard<std::mutex> lock(mutex_);
        pending_.users = users;
    };
    backend_->onError = [this](const std::string& error) {
        std::lock_guard<std::mutex> lock(mutex_);
        pending_.error = error;
    };
    backend_->onDisconnected = [this] {
        std::lock_guard<std::mutex> lock(mutex_);
        pending_.disconnected = true;
    };
}

ChatClient::~ChatClient()
{
    disconnect();
}

void ChatClient::setBackend(std::unique_ptr<ChatBackend> backend)
{
    if (!backend) {
        throw std::invalid_argument("A chat backend is required.");
    }
    // Stop the old reader while its callbacks and their destination still exist.
    disconnect();
    backend_ = std::move(backend);
    bindCallbacks();
}

void ChatClient::connect(const std::string& username, const std::string& host, uint16_t port)
{
    if (state_.connected) {
        return;
    }
    {
        // A failed attempt can have queued a synchronous error before a retry.
        std::lock_guard<std::mutex> lock(mutex_);
        pending_ = {};
    }
    state_ = {};
    if (username.find_first_not_of(" \t") == std::string::npos) {
        state_.error = "Enter a username to join.";
        return;
    }
    state_.connected = backend_->connectToChat(username, host, port);
    if (!state_.connected) {
        // update() will prefer any specific error reported during connectToChat().
        state_.error = "Could not connect to chat.";
    }
}

void ChatClient::send(const std::string& text)
{
    if (state_.connected && !text.empty()) {
        backend_->sendMessage(text);
    }
}

void ChatClient::disconnect()
{
    // The backend joins its reader and may call us back. Never hold mutex_ here.
    backend_->disconnect();
    state_ = {};
    std::lock_guard<std::mutex> lock(mutex_);
    pending_ = {};
}

const ChatState& ChatClient::update()
{
    Pending events;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        std::swap(events, pending_);
    }
    if (events.disconnected || !events.error.empty()) {
        // Finish shutdown on the UI thread, after either backend reports a failure.
        disconnect();
        state_.error = events.error.empty() ? "Disconnected from chat." : events.error;
    } else if (state_.connected) {
        if (events.users) {
            state_.users = std::move(*events.users);
        }
        state_.messages.insert(state_.messages.end(), events.messages.begin(), events.messages.end());
    }
    return state_;
}
