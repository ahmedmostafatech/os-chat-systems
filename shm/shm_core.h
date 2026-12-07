#pragma once

#include "common.h"
#include <cstdint>

// Magic signature & version to verify initialized shared memory
constexpr uint32_t SHM_MAGIC   = 0x4F534348; // "OSCH"
constexpr uint32_t SHM_VERSION = 1;

// Default blocking/polling timeouts (milliseconds)
constexpr uint32_t SHM_PUSH_TIMEOUT_MS = 100; // Drop/skip if a slow reader's mailbox is full
constexpr uint32_t SHM_POP_TIMEOUT_MS  = 250; // Allows reader thread to check stop flag cleanly

// Single user entry in the shared registry (POD only)
struct UserSlot {
    bool     active;
    uint32_t pid;                    // Windows Process ID (used to detect crashed processes)
    char     username[MAX_USERNAME];
};

// Per-user circular ring buffer mailbox (POD only)
struct UserMailbox {
    int         head;                // Next write index [0 .. MAILBOX_SIZE - 1]
    int         tail;                // Next read index  [0 .. MAILBOX_SIZE - 1]
    ChatMessage buffer[MAILBOX_SIZE];
};

// Entire memory-mapped layout inside Local\oschat_shm
struct SharedChatBlock {
    uint32_t    magic;
    uint32_t    version;
    UserSlot    users[MAX_USERS];
    UserMailbox mailboxes[MAX_USERS];
};

// Status codes for core_mailbox_pop
enum class ShmPopResult {
    Success = 0,
    Timeout = 1,
    Error   = 2
};

// ============================================================================
// Sync Core API (Owned by Abdelrahman - feature/shm-core)
// Rules:
// - Session Layer (Ahmed) MUST ONLY access shared state through these functions.
// - All functions are thread-safe and process-safe via Win32 Named Mutexes & Semaphores.
// ============================================================================

// Opens or creates Local\oschat_shm and all Win32 synchronization handles.
// Uses SHM_INIT_MUTEX to ensure only the first process zero-initializes SharedChatBlock.
bool core_init();

// Unmaps view and closes all Win32 handles for the current process.
void core_close();

// Atomically checks username uniqueness, finds a free slot [0..MAX_USERS-1],
// marks it active with pid, and resets its mailbox & semaphores.
// Returns slot index [0..MAX_USERS-1], or -1 if full or username already taken.
int core_registry_add(const char* username, uint32_t pid);

// Atomically deactivates a slot and resets its mailbox state.
void core_registry_remove(int slot);

// Copies active usernames into out_names and writes their slot indices into out_slots.
// Returns the number of active users copied [0..MAX_USERS].
int core_registry_list(char out_names[][MAX_USERNAME], int out_slots[]);

// Reads metadata for a specific slot safely. Returns false if slot is invalid or inactive.
bool core_registry_get_slot(int slot, UserSlot& out_user);

// Pushes a message into target `slot`'s ring buffer.
// Waits up to `timeout_ms` on that slot's `empty` semaphore.
// Returns false on timeout (full mailbox) or inactive slot.
bool core_mailbox_push(int slot, const ChatMessage& msg, uint32_t timeout_ms = SHM_PUSH_TIMEOUT_MS);

// Pops the next message from `slot`'s ring buffer.
// Waits up to `timeout_ms` on that slot's `full` semaphore.
ShmPopResult core_mailbox_pop(int slot, ChatMessage& out_msg, uint32_t timeout_ms = SHM_POP_TIMEOUT_MS);

