#include "SharedMemBackend.h"

#include "shm_session.h"

SharedMemBackend::~SharedMemBackend()
{
    disconnect();
}

bool SharedMemBackend::connectToChat(const std::string& username,
                                     const std::string& host,
                                     uint16_t port)
{
    // Shared memory is local; keep these arguments to match ChatBackend.
    (void)host;
    (void)port;

    if (running_) {
        disconnect();
    }

    if (!chat_join(username)) {
        if (onError) {
            onError("Failed to join Shared Memory chat (name taken or room full).");
        }
        return false;
    }

    running_ = true;
    last_users_ = chat_active_users();
    if (onUsersUpdated) {
        onUsersUpdated(last_users_);
    }

    reader_thread_ = std::thread(&SharedMemBackend::readerLoop, this);
    return true;
}

void SharedMemBackend::sendMessage(const std::string& text)
{
    if (!running_) {
        if (onError) {
            onError("Not connected to Shared Memory chat.");
        }
        return;
    }

    chat_broadcast(text);
}

void SharedMemBackend::disconnect()
{
    const bool was_running = running_.exchange(false);
    if (!was_running) {
        return;
    }

    // Finish all reads and callbacks before changing the session state.
    if (reader_thread_.joinable()) {
        reader_thread_.join();
    }

    chat_leave();
    last_users_.clear();
    if (onDisconnected) {
        onDisconnected();
    }
}

void SharedMemBackend::readerLoop()
{
    while (running_) {
        ChatMessage message{};
        // The timeout lets an idle reader notice the stop request.
        const ShmPopResult result =
            chat_receive_next(message, SHM_POP_TIMEOUT_MS);

        if (result == ShmPopResult::Success) {
            if (onMessageReceived) {
                onMessageReceived(message);
            }
        } else if (result == ShmPopResult::Error) {
            if (onError) {
                onError("Shared Memory mailbox read error.");
            }
            break;
        }

        const auto current_users = chat_active_users();
        if (current_users != last_users_) {
            last_users_ = current_users;
            if (onUsersUpdated) {
                onUsersUpdated(last_users_);
            }
        }
    }
}
