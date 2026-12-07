#pragma once

#include <cstdint>

// Shared project limits
constexpr int MAX_USERS    = 8;
constexpr int MAX_USERNAME = 32;
constexpr int MAX_MSG_LEN  = 256;
constexpr int MAILBOX_SIZE = 64;

// System A (Sockets) defaults
constexpr uint16_t DEFAULT_PORT = 5050;
constexpr const char* DEFAULT_HOST = "127.0.0.1";

// System B (Windows Shared Memory & Sync) object names
constexpr const char* SHM_OBJ_NAME       = "Local\\oschat_shm";
constexpr const char* SHM_INIT_MUTEX     = "Local\\oschat_init_mutex";
constexpr const char* SHM_REGISTRY_MUTEX = "Local\\oschat_reg_mutex";
constexpr const char* SEM_EMPTY_PREFIX   = "Local\\oschat_empty_";
constexpr const char* SEM_FULL_PREFIX    = "Local\\oschat_full_";
constexpr const char* MUTEX_MBOX_PREFIX  = "Local\\oschat_mbox_";

// Plain Old Data (POD) message struct — safe for both Shared Memory and Sockets
struct ChatMessage {
    char sender[MAX_USERNAME];
    char text[MAX_MSG_LEN];
    int64_t timestamp;
};

