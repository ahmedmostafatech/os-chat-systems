#pragma once

#include "shm_core.h"

#include <cstdint>
#include <string>
#include <vector>

// Remove registry entries that belong to processes that are no longer alive.
void chat_reap_dead_users();

// Join the shared chat and start using one mailbox for this process.
bool chat_join(const std::string& username);

// Send one chat message to every active user.
void chat_broadcast(const std::string& text);

// Leave the chat and release this process's registry slot.
void chat_leave();

// Return a snapshot of the currently active usernames.
std::vector<std::string> chat_active_users();

// Return the mailbox slot assigned to this session.
int chat_my_slot();

// Return the username stored when this session joined.
std::string chat_my_username();

// Check whether this process has joined the shared chat.
bool chat_is_connected();

// Wait for the next message in this session's mailbox.
ShmPopResult chat_receive_next(
    ChatMessage& out_msg, uint32_t timeout_ms = SHM_POP_TIMEOUT_MS);
