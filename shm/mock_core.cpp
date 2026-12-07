#include "shm_core.h"

#include <array>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>

namespace {

// This mock shares state between threads in one process only. The real core
// will replace this file with named Win32 objects and mapped shared memory.
struct MockState {
    std::mutex mutex;
    std::array<std::condition_variable, MAX_USERS> readable;
    std::array<std::condition_variable, MAX_USERS> writable;
    SharedChatBlock block{};
    std::array<int, MAX_USERS> counts{};
    std::array<uint64_t, MAX_USERS> generations{};
    bool initialized = false;
};

MockState state;

bool valid_slot(int slot)
{
    return slot >= 0 && slot < MAX_USERS;
}

// Call only while holding state.mutex.
bool active_slot(int slot)
{
    return state.initialized && valid_slot(slot) && state.block.users[slot].active;
}

// A waiter belongs to one registration, even if that slot is later reused.
// Call only while holding state.mutex.
bool same_registration(int slot, uint64_t generation)
{
    return active_slot(slot) && state.generations[slot] == generation;
}

void notify_slot(int slot)
{
    state.readable[slot].notify_all();
    state.writable[slot].notify_all();
}

} // namespace

bool core_init()
{
    std::lock_guard<std::mutex> lock(state.mutex);
    if (!state.initialized) {
        state.block = {};
        state.block.magic = SHM_MAGIC;
        state.block.version = SHM_VERSION;
        state.counts.fill(0);
        state.initialized = true;
    }
    return true;
}

void core_close()
{
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        if (!state.initialized) {
            return;
        }
        state.initialized = false;
        state.block = {};
        state.counts.fill(0);
        // Keep generations outside the POD block and preserve them on init.
        // A close/init cycle must not revive operations from an old session.
        for (auto& generation : state.generations) {
            ++generation;
        }
    }
    for (int slot = 0; slot < MAX_USERS; ++slot) {
        notify_slot(slot);
    }
}

int core_registry_add(const char* username, uint32_t pid)
{
    if (username == nullptr) {
        return -1;
    }
    int length = 0;
    while (length < MAX_USERNAME && username[length] != '\0') {
        ++length;
    }
    if (length == 0 || length == MAX_USERNAME) {
        return -1;
    }

    std::unique_lock<std::mutex> lock(state.mutex);
    if (!state.initialized) {
        return -1;
    }
    int free_slot = -1;
    for (int slot = 0; slot < MAX_USERS; ++slot) {
        const auto& user = state.block.users[slot];
        if (user.active) {
            if (std::strcmp(user.username, username) == 0) {
                return -1;
            }
        } else if (free_slot == -1) {
            free_slot = slot;
        }
    }
    if (free_slot == -1) {
        return -1;
    }

    auto& user = state.block.users[free_slot];
    user = {};
    user.active = true;
    user.pid = pid;
    std::memcpy(user.username, username, static_cast<std::size_t>(length));
    state.block.mailboxes[free_slot] = {};
    state.counts[free_slot] = 0;
    ++state.generations[free_slot];
    lock.unlock();
    notify_slot(free_slot);
    return free_slot;
}

void core_registry_remove(int slot)
{
    std::unique_lock<std::mutex> lock(state.mutex);
    if (!active_slot(slot)) {
        return;
    }
    state.block.users[slot] = {};
    state.block.mailboxes[slot] = {};
    state.counts[slot] = 0;
    ++state.generations[slot];
    lock.unlock();
    notify_slot(slot);
}

int core_registry_list(char out_names[][MAX_USERNAME], int out_slots[])
{
    std::lock_guard<std::mutex> lock(state.mutex);
    if (!state.initialized || out_names == nullptr || out_slots == nullptr) {
        return 0;
    }
    int count = 0;
    for (int slot = 0; slot < MAX_USERS; ++slot) {
        const auto& user = state.block.users[slot];
        if (user.active) {
            std::memcpy(out_names[count], user.username, MAX_USERNAME);
            out_slots[count] = slot;
            ++count;
        }
    }
    return count;
}

bool core_registry_get_slot(int slot, UserSlot& out_user)
{
    std::lock_guard<std::mutex> lock(state.mutex);
    if (!active_slot(slot)) {
        return false;
    }
    out_user = state.block.users[slot];
    return true;
}

bool core_mailbox_push(int slot, const ChatMessage& msg, uint32_t timeout_ms)
{
    std::unique_lock<std::mutex> lock(state.mutex);
    if (!active_slot(slot)) {
        return false;
    }
    const auto generation = state.generations[slot];
    const bool ready = state.writable[slot].wait_for(
        lock, std::chrono::milliseconds(timeout_ms), [slot, generation] {
            return !same_registration(slot, generation) ||
                   state.counts[slot] < MAILBOX_SIZE;
        });
    if (!ready || !same_registration(slot, generation)) {
        return false;
    }

    auto& mailbox = state.block.mailboxes[slot];
    mailbox.buffer[mailbox.head] = msg;
    mailbox.head = (mailbox.head + 1) % MAILBOX_SIZE;
    ++state.counts[slot];
    lock.unlock();
    state.readable[slot].notify_one();
    return true;
}

ShmPopResult core_mailbox_pop(int slot, ChatMessage& out_msg, uint32_t timeout_ms)
{
    std::unique_lock<std::mutex> lock(state.mutex);
    if (!active_slot(slot)) {
        return ShmPopResult::Error;
    }
    const auto generation = state.generations[slot];
    const bool ready = state.readable[slot].wait_for(
        lock, std::chrono::milliseconds(timeout_ms), [slot, generation] {
            return !same_registration(slot, generation) || state.counts[slot] > 0;
        });
    if (!same_registration(slot, generation)) {
        return ShmPopResult::Error;
    }
    if (!ready) {
        return ShmPopResult::Timeout;
    }

    auto& mailbox = state.block.mailboxes[slot];
    out_msg = mailbox.buffer[mailbox.tail];
    mailbox.tail = (mailbox.tail + 1) % MAILBOX_SIZE;
    --state.counts[slot];
    lock.unlock();
    state.writable[slot].notify_one();
    return ShmPopResult::Success;
}
