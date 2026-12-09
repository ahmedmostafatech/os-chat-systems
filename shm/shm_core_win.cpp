#include "shm_core.h"
#include <windows.h>
#include <cstring>
#include <string>

namespace {

HANDLE gMap = NULL;
SharedChatBlock* gBlock = NULL;
HANDLE gInitMutex = NULL;
HANDLE gRegistryMutex = NULL;
HANDLE gSlotMutex[MAX_USERS] = {};
HANDLE gEmptySem[MAX_USERS] = {};
HANDLE gFullSem[MAX_USERS] = {};

std::string slotName(const char* prefix, int slot) {
    return std::string(prefix) + std::to_string(slot);
}

int nameLen(const char* name) {
    int len = 0;
    while (len < MAX_USERNAME && name[len] != '\0') {
        len++;
    }
    return len;
}

bool validSlot(int slot) {
    return slot >= 0 && slot < MAX_USERS;
}

bool hasBlock() {
    return gBlock != NULL;
}

void closeHandleIf(HANDLE& h) {
    if (h != NULL) {
        CloseHandle(h);
        h = NULL;
    }
}

void resetMailboxState(int slot) {
    gBlock->mailboxes[slot].head = 0;
    gBlock->mailboxes[slot].tail = 0;
    std::memset(gBlock->mailboxes[slot].buffer, 0, sizeof(gBlock->mailboxes[slot].buffer));
    while (WaitForSingleObject(gFullSem[slot], 0) == WAIT_OBJECT_0) {
        ReleaseSemaphore(gEmptySem[slot], 1, NULL);
    }
}

}

bool core_init() {
    if (gBlock != NULL) {
        return true;
    }

    gInitMutex = CreateMutexA(NULL, FALSE, SHM_INIT_MUTEX);
    if (gInitMutex == NULL) {
        return false;
    }

    WaitForSingleObject(gInitMutex, INFINITE);

    gMap = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(SharedChatBlock), SHM_OBJ_NAME);
    if (gMap == NULL) {
        ReleaseMutex(gInitMutex);
        closeHandleIf(gInitMutex);
        return false;
    }

    bool createdNew = (GetLastError() != ERROR_ALREADY_EXISTS);

    gBlock = (SharedChatBlock*)MapViewOfFile(gMap, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedChatBlock));
    if (gBlock == NULL) {
        closeHandleIf(gMap);
        ReleaseMutex(gInitMutex);
        closeHandleIf(gInitMutex);
        return false;
    }

    if (createdNew) {
        std::memset(gBlock, 0, sizeof(SharedChatBlock));
        gBlock->magic = SHM_MAGIC;
        gBlock->version = SHM_VERSION;
    } else {
        if (gBlock->magic != SHM_MAGIC || gBlock->version != SHM_VERSION) {
            UnmapViewOfFile(gBlock);
            gBlock = NULL;
            closeHandleIf(gMap);
            ReleaseMutex(gInitMutex);
            closeHandleIf(gInitMutex);
            return false;
        }
    }

    gRegistryMutex = CreateMutexA(NULL, FALSE, SHM_REGISTRY_MUTEX);
    if (gRegistryMutex == NULL) {
        UnmapViewOfFile(gBlock);
        gBlock = NULL;
        closeHandleIf(gMap);
        ReleaseMutex(gInitMutex);
        closeHandleIf(gInitMutex);
        return false;
    }

    for (int i = 0; i < MAX_USERS; i++) {
        gSlotMutex[i] = CreateMutexA(NULL, FALSE, slotName(MUTEX_MBOX_PREFIX, i).c_str());
        gEmptySem[i] = CreateSemaphoreA(NULL, MAILBOX_SIZE, MAILBOX_SIZE, slotName(SEM_EMPTY_PREFIX, i).c_str());
        gFullSem[i] = CreateSemaphoreA(NULL, 0, MAILBOX_SIZE, slotName(SEM_FULL_PREFIX, i).c_str());

        if (gSlotMutex[i] == NULL || gEmptySem[i] == NULL || gFullSem[i] == NULL) {
            for (int j = 0; j <= i; j++) {
                closeHandleIf(gSlotMutex[j]);
                closeHandleIf(gEmptySem[j]);
                closeHandleIf(gFullSem[j]);
            }
            closeHandleIf(gRegistryMutex);
            UnmapViewOfFile(gBlock);
            gBlock = NULL;
            closeHandleIf(gMap);
            ReleaseMutex(gInitMutex);
            closeHandleIf(gInitMutex);
            return false;
        }
    }

    ReleaseMutex(gInitMutex);
    return true;
}

void core_close() {
    if (gBlock != NULL) {
        UnmapViewOfFile(gBlock);
        gBlock = NULL;
    }

    for (int i = 0; i < MAX_USERS; i++) {
        closeHandleIf(gSlotMutex[i]);
        closeHandleIf(gEmptySem[i]);
        closeHandleIf(gFullSem[i]);
    }

    closeHandleIf(gRegistryMutex);
    closeHandleIf(gMap);
    closeHandleIf(gInitMutex);
}

int core_registry_add(const char* username, uint32_t pid) {
    if (username == NULL || !hasBlock() || gRegistryMutex == NULL) {
        return -1;
    }

    int len = nameLen(username);
    if (len <= 0 || len >= MAX_USERNAME) {
        return -1;
    }

    WaitForSingleObject(gRegistryMutex, INFINITE);

    int freeSlot = -1;
    for (int i = 0; i < MAX_USERS; i++) {
        if (gBlock->users[i].active) {
            if (std::strcmp(gBlock->users[i].username, username) == 0) {
                ReleaseMutex(gRegistryMutex);
                return -1;
            }
        } else if (freeSlot == -1) {
            freeSlot = i;
        }
    }

    if (freeSlot == -1) {
        ReleaseMutex(gRegistryMutex);
        return -1;
    }

    WaitForSingleObject(gSlotMutex[freeSlot], INFINITE);
    gBlock->users[freeSlot].active = true;
    gBlock->users[freeSlot].pid = pid;
    std::memset(gBlock->users[freeSlot].username, 0, MAX_USERNAME);
    std::memcpy(gBlock->users[freeSlot].username, username, len);
    resetMailboxState(freeSlot);
    ReleaseMutex(gSlotMutex[freeSlot]);

    ReleaseMutex(gRegistryMutex);
    return freeSlot;
}

void core_registry_remove(int slot) {
    if (!validSlot(slot) || !hasBlock() || gRegistryMutex == NULL) {
        return;
    }

    WaitForSingleObject(gRegistryMutex, INFINITE);

    if (!gBlock->users[slot].active) {
        ReleaseMutex(gRegistryMutex);
        return;
    }

    WaitForSingleObject(gSlotMutex[slot], INFINITE);
    gBlock->users[slot].active = false;
    gBlock->users[slot].pid = 0;
    std::memset(gBlock->users[slot].username, 0, MAX_USERNAME);
    resetMailboxState(slot);
    ReleaseMutex(gSlotMutex[slot]);

    ReleaseMutex(gRegistryMutex);
}

int core_registry_list(char out_names[][MAX_USERNAME], int out_slots[]) {
    if (!hasBlock() || gRegistryMutex == NULL || out_names == NULL || out_slots == NULL) {
        return 0;
    }

    WaitForSingleObject(gRegistryMutex, INFINITE);

    int count = 0;
    for (int i = 0; i < MAX_USERS; i++) {
        if (gBlock->users[i].active) {
            std::memcpy(out_names[count], gBlock->users[i].username, MAX_USERNAME);
            out_slots[count] = i;
            count++;
        }
    }

    ReleaseMutex(gRegistryMutex);
    return count;
}

bool core_registry_get_slot(int slot, UserSlot& out_user) {
    if (!validSlot(slot) || !hasBlock() || gRegistryMutex == NULL) {
        return false;
    }

    WaitForSingleObject(gRegistryMutex, INFINITE);

    if (!gBlock->users[slot].active) {
        ReleaseMutex(gRegistryMutex);
        return false;
    }

    out_user = gBlock->users[slot];
    ReleaseMutex(gRegistryMutex);
    return true;
}

bool core_mailbox_push(int slot, const ChatMessage& msg, uint32_t timeout_ms) {
    if (!validSlot(slot) || !hasBlock()) {
        return false;
    }

    DWORD waitResult = WaitForSingleObject(gEmptySem[slot], timeout_ms);
    if (waitResult != WAIT_OBJECT_0) {
        return false;
    }

    WaitForSingleObject(gSlotMutex[slot], INFINITE);

    if (!gBlock->users[slot].active) {
        ReleaseMutex(gSlotMutex[slot]);
        ReleaseSemaphore(gEmptySem[slot], 1, NULL);
        return false;
    }

    gBlock->mailboxes[slot].buffer[gBlock->mailboxes[slot].head] = msg;
    gBlock->mailboxes[slot].head = (gBlock->mailboxes[slot].head + 1) % MAILBOX_SIZE;

    ReleaseMutex(gSlotMutex[slot]);
    ReleaseSemaphore(gFullSem[slot], 1, NULL);
    return true;
}

ShmPopResult core_mailbox_pop(int slot, ChatMessage& out_msg, uint32_t timeout_ms) {
    if (!validSlot(slot) || !hasBlock()) {
        return ShmPopResult::Error;
    }

    DWORD waitResult = WaitForSingleObject(gFullSem[slot], timeout_ms);
    if (waitResult == WAIT_TIMEOUT) {
        return ShmPopResult::Timeout;
    }
    if (waitResult != WAIT_OBJECT_0) {
        return ShmPopResult::Error;
    }

    WaitForSingleObject(gSlotMutex[slot], INFINITE);

    if (!gBlock->users[slot].active) {
        ReleaseMutex(gSlotMutex[slot]);
        ReleaseSemaphore(gFullSem[slot], 1, NULL);
        return ShmPopResult::Error;
    }

    out_msg = gBlock->mailboxes[slot].buffer[gBlock->mailboxes[slot].tail];
    gBlock->mailboxes[slot].tail = (gBlock->mailboxes[slot].tail + 1) % MAILBOX_SIZE;

    ReleaseMutex(gSlotMutex[slot]);
    ReleaseSemaphore(gEmptySem[slot], 1, NULL);
    return ShmPopResult::Success;
}
