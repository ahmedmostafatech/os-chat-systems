#include "shm_session.h"

#include <ctime>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace {

int g_my_slot = -1; // -1 means this process has not joined.
std::string g_my_username; // Keep the name used in outgoing messages.

// Return the process ID in the format used by the shared registry.
uint32_t current_process_id()
{
#ifdef _WIN32
    return static_cast<uint32_t>(GetCurrentProcessId());
#else
    return static_cast<uint32_t>(getpid());
#endif
}

// Copy text into a fixed-size message field and keep it null-terminated.
void copy_string(char* destination, std::size_t capacity, const std::string& value)
{
    if (capacity == 0) {
        return;
    }

    strncpy(destination, value.c_str(), capacity - 1);
    destination[capacity - 1] = '\0';
}

// Send the same message to a snapshot of all active mailboxes.
void send_to_active_users(const ChatMessage& message)
{
    char names[MAX_USERS][MAX_USERNAME]{};
    int slots[MAX_USERS]{};
    const int count = core_registry_list(names, slots);

    for (int i = 0; i < count; ++i) {
        // A slow mailbox may time out; other users still get the message.
        core_mailbox_push(slots[i], message);
    }
}

// Build a system message for a user joining or leaving the chat.
void send_system_message(const std::string& text)
{
    ChatMessage message{};
    copy_string(message.sender, MAX_USERNAME, "System");
    copy_string(message.text, MAX_MSG_LEN, text);
    message.timestamp = static_cast<int64_t>(std::time(nullptr));
    send_to_active_users(message);
}

} // namespace

// Reclaim slots that belong to processes that have already exited.
void chat_reap_dead_users()
{
    const uint32_t my_pid = current_process_id();

    for (int slot = 0; slot < MAX_USERS; ++slot) {
        UserSlot user{};
        if (!core_registry_get_slot(slot, user)) {
            continue;
        }

#ifdef _WIN32
        // Never inspect an empty slot or this process's own registration.
        if (user.pid == 0 || user.pid == my_pid) {
            continue;
        }

        HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, user.pid);
        if (process == nullptr) {
            // An unreachable process cannot keep a mailbox forever.
            core_registry_remove(slot);
            continue;
        }

        const DWORD result = WaitForSingleObject(process, 0);
        CloseHandle(process);
        if (result == WAIT_OBJECT_0) {
            core_registry_remove(slot);
        }
#else
        // The mock core is process-local on non-Windows builds.
        (void)user;
#endif
    }
}

// Initialize the core and register this session under the chosen name.
bool chat_join(const std::string& username)
{
    if (username.empty() || username.size() >= MAX_USERNAME ||
        username.find('\0') != std::string::npos || g_my_slot >= 0) {
        return false;
    }

    if (!core_init()) {
        return false;
    }

    chat_reap_dead_users();

    const int slot = core_registry_add(username.c_str(), current_process_id());
    if (slot < 0) {
        core_close();
        return false;
    }

    g_my_slot = slot;
    g_my_username = username;
    send_system_message(username + " joined the chat");
    return true;
}

// Build one user message and copy it to every active mailbox.
void chat_broadcast(const std::string& text)
{
    if (text.empty() || g_my_slot < 0 || g_my_username.empty()) {
        return;
    }

    ChatMessage message{};
    copy_string(message.sender, MAX_USERNAME, g_my_username);
    copy_string(message.text, MAX_MSG_LEN, text);
    message.timestamp = static_cast<int64_t>(std::time(nullptr));
    send_to_active_users(message);
}

// Announce the departure, then release this session's slot.
void chat_leave()
{
    if (g_my_slot < 0) {
        return;
    }

    send_system_message(g_my_username + " left the chat");
    core_registry_remove(g_my_slot);
    g_my_slot = -1;
    g_my_username.clear();
    core_close();
}

// Return the current list of names after cleaning up exited processes.
std::vector<std::string> chat_active_users()
{
    chat_reap_dead_users();

    char names[MAX_USERS][MAX_USERNAME]{};
    int slots[MAX_USERS]{};
    const int count = core_registry_list(names, slots);

    std::vector<std::string> users;
    users.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        users.emplace_back(names[i]);
    }
    return users;
}

// Return the slot currently used by this session.
int chat_my_slot()
{
    return g_my_slot;
}

// Return the name saved for this session.
std::string chat_my_username()
{
    return g_my_username;
}

// Report whether a registry slot is assigned to this session.
bool chat_is_connected()
{
    return g_my_slot >= 0;
}

// Read one message from this session's own mailbox.
ShmPopResult chat_receive_next(ChatMessage& out_msg, uint32_t timeout_ms)
{
    if (g_my_slot < 0) {
        return ShmPopResult::Error;
    }
    return core_mailbox_pop(g_my_slot, out_msg, timeout_ms);
}
