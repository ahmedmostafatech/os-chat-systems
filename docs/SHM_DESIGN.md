## Overview

System B runs chat clients on the same Windows machine. The planned Win32 core maps one named memory block, `Local\oschat_shm`, shared by all participating processes. The Session Layer implements joining, leaving, broadcasting, and GUI callbacks through the core API.

A single shared queue cannot broadcast to multiple readers: popping removes a message, so only one reader would receive each queued item. Instead, each of the `MAX_USERS = 8` registry slots owns a circular mailbox with `MAILBOX_SIZE = 64` messages. To broadcast, the Session Layer takes a registry snapshot and pushes a copy into each intended recipient's mailbox. Every reader consumes its own mailbox independently. كل مستخدم ليه صندوقه، عشان الرسالة توصل لكل المستلمين.

The current implementation, `shm/mock_core.cpp`, provides this behavior inside one process using standard C++ synchronization. The Win32 mapping and named synchronization described below are the contract for the future `shm_core_win.cpp`; they are not implemented by the mock.

## Shared Memory Layout

`shm/shm_core.h` defines the layout shared by both implementations:

| Type | Contents and purpose |
|---|---|
| `ChatMessage` | Fixed arrays `sender[32]` and `text[256]`, plus an `int64_t timestamp`; defined in `common/common.h`. |
| `UserSlot` | `active`, the Windows process ID `pid`, and `username[MAX_USERNAME]`. The PID supports Session Layer crash checks. |
| `UserMailbox` | `head` is the next write index, `tail` the next read index, followed by `buffer[MAILBOX_SIZE]`. Indices wrap modulo 64. |
| `SharedChatBlock` | `magic`, `version`, `users[MAX_USERS]`, and `mailboxes[MAX_USERS]`. `SHM_MAGIC = 0x4F534348` identifies OSCH; `SHM_VERSION = 1` identifies this layout. |

The mapped data must remain POD: fixed arrays and scalar fields only. Do not put `std::string`, `std::vector`, pointers, mutex objects, or process-local handles in it. Every process must use the same layout and compatible compiler settings. Occupancy is represented by the Win32 semaphore counts; the mock keeps equivalent counts outside the POD block.

The early memory budget is roughly 145 KB. With the usual Windows ABI and this exact layout, the more precise estimate is `sizeof(ChatMessage) = 296`, `sizeof(UserSlot) = 40`, `sizeof(UserMailbox) = 18,952`, and `sizeof(SharedChatBlock) = 151,944` bytes: about 148.4 KiB or 152 KB. Use the actual build's `sizeof(SharedChatBlock)` when creating the mapping; synchronization handles and kernel bookkeeping are additional.

## Semaphores / Mutexes

These are the exact object names declared in `common/common.h`. `<i>` is the decimal slot index from 0 through 7; the `Local\` namespace scopes objects to the Windows session.

| Object name | Type | Purpose and initial state |
|---|---|---|
| `Local\oschat_init_mutex` | Named mutex | Serializes opening/creating and initializing the mapping and related synchronization objects. |
| `Local\oschat_reg_mutex` | Named mutex | Protects atomic registry add, remove, list, and slot metadata reads. |
| `Local\oschat_empty_<i>` | Counting semaphore | Available mailbox entries; initial count 64, maximum 64. |
| `Local\oschat_full_<i>` | Counting semaphore | Queued mailbox messages; initial count 0, maximum 64. |
| `Local\oschat_mbox_<i>` | Named mutex | Protects that mailbox's head, tail, and message copies. |

Inside the initialization mutex, call `CreateFileMapping` and first check that it succeeded. Capture `GetLastError()` immediately after that call: `GetLastError() != ERROR_ALREADY_EXISTS` identifies a newly created mapping. Only its creator zero-initializes the block and writes the magic/version. Processes opening an existing mapping verify its magic/version instead of clearing live users or messages.

A push waits for an empty entry, locks the mailbox, copies one message and advances `head`, then signals a full entry. A pop waits for a full entry, locks the mailbox, copies one message and advances `tail`, then signals an empty entry. The real core must coordinate registry changes and mailbox resets so in-flight operations cannot use a removed or reassigned slot. Establish a consistent lock order and never hold the registry mutex while waiting for mailbox capacity.

## Core API Contract

Abdelrahman owns the Sync Core (`feature/shm-core`); Ahmed owns the Session Layer (`feature/shm-session`). The Session Layer must use only these eight functions and must never touch raw mapped pointers, shared indices, synchronization handles, or semaphore counts.

| Function | Contract |
|---|---|
| `core_init()` | Opens/creates the mapping and synchronization resources; returns whether initialization succeeded. |
| `core_close()` | Releases the current process's mapping view and handles. The Session Layer should stop/join its worker threads before normal shutdown. |
| `core_registry_add(username, pid)` | Atomically checks uniqueness, reserves a free slot, stores metadata, and resets its mailbox. Returns slot 0–7 or `-1` for failure. |
| `core_registry_remove(slot)` | Deactivates the slot and resets its mailbox and synchronization state. |
| `core_registry_list(out_names, out_slots)` | Copies a snapshot of active names and matching slot indices; returns count 0–8. Callers supply arrays with `MAX_USERS` entries. |
| `core_registry_get_slot(slot, out_user)` | Copies metadata for an active slot; returns `false` if the slot is invalid or inactive. |
| `core_mailbox_push(slot, msg, timeout_ms)` | Queues a message for an active recipient; returns `false` on failure, including a full-mailbox timeout. Default timeout is `SHM_PUSH_TIMEOUT_MS = 100` ms. |
| `core_mailbox_pop(slot, out_msg, timeout_ms)` | Retrieves the next message in FIFO order. Returns `ShmPopResult::Success`, `Timeout`, or `Error`. Default timeout is `SHM_POP_TIMEOUT_MS = 250` ms. |

Names are nonempty, null-terminated strings of at most `MAX_USERNAME - 1` bytes. The mock rejects invalid names, duplicate names, invalid slots, and operations before initialization. Failure does not overwrite output messages or metadata. The Session Layer is responsible for valid message contents and for deciding which recipients receive each broadcast.

Registry snapshots can become stale immediately after copying: users may leave or slots may be reused. Core operations must recheck active state under synchronization. A slot index alone is not a permanent user identity; Session Layer routing and crash cleanup must account for reuse rather than assume an old snapshot still names the same user.

## Full-buffer Policy & Crash Recovery

When a slow or frozen reader fills its 64-entry mailbox, `core_mailbox_push` waits at most the requested timeout for capacity; the default is 100 ms. On timeout, drop that message for that recipient and continue broadcasting to other recipients. Do not retry indefinitely or hold shared registry locks across the wait. Other readers can continue consuming their own mailboxes. Sequential broadcasting can still spend up to 100 ms per full recipient, so the policy bounds capacity waits rather than promising zero broadcast delay.

A reader uses the 250 ms default pop timeout to periodically check its stop flag and shut down without an indefinite empty-mailbox wait.

The Session Layer periodically inspects active users for crashed processes:

1. Obtain a registry snapshot and the slot's PID through the core API.
2. Call `OpenProcess(SYNCHRONIZE, FALSE, user.pid)`.
3. If a valid handle returns, `WaitForSingleObject(hProc, 0) == WAIT_OBJECT_0` confirms that the process exited. Alternatively, open with the query rights required by `GetExitCodeProcess` and check for an exit code other than `STILL_ACTIVE`.
4. Close the process handle. For a confirmed exited user that still owns that slot, call `core_registry_remove(slot)` to reclaim it and reset its mailbox.

An `OpenProcess` failure alone does not prove a crash; access restrictions can also cause it. Coordinate cleanup with slot reuse so an old PID snapshot cannot remove a newly registered user. PID reuse is another reason to keep identity checks explicit. The fixed API does not provide an atomic compare-and-remove operation, so the real core and Session Layer must agree how registration and crash cleanup are coordinated before supporting concurrent slot replacement.

Registry reclamation does not itself repair every interrupted synchronization operation. The future Win32 core must handle abandoned mutex ownership and any semaphore/mailbox inconsistency caused by a process exiting mid-operation. The current mock cannot simulate process death or Windows kernel abandonment behavior.

## Notes

Windows releases a process's mapping views and handles when it exits. Each named kernel object is destroyed after its last handle/reference closes; a mapping's data disappears after its last view/reference is released. This automatic cleanup does not erase an abandoned active registry entry while other clients still hold the shared block, which is why Session Layer crash recovery is required.

Parallel development uses the same header with one implementation at a time:

- Ahmed can build `chat_join`, `chat_leave`, `chat_broadcast`, `SharedMemBackend`, and a CLI simulation against `shm/mock_core.cpp` immediately. Run simulated clients as threads in one executable: separate mock processes do not share state.
- The mock uses a process-local `SharedChatBlock`, `std::mutex`, and `std::condition_variable`. Initialization is idempotent within the process. Closing it resets mock state and wakes blocked operations; removing/reusing a slot invalidates old waiters. It is thread-safe, not process-safe.
- For a simulation with multiple client threads, initialize the core once for the whole process. A single client's leave operation calls `core_registry_remove` for its slot; it must not call `core_close`, which resets every simulated client's state. Close the core only when the entire simulation shuts down.
- Abdelrahman implements the real `shm_core_win.cpp` using named mappings, mutexes, and semaphores. That implementation must make the contract safe across Windows processes.
- When the real core is ready, select it instead of `mock_core.cpp` in the relevant CMake target. Never link both implementations: they define the same eight symbols. The current root CMake file remains a skeleton.

الـ mock للتطوير بالتوازي جوه نفس البرنامج؛ تجربة أكتر من نافذة مستقلة تستنى نسخة Win32 الحقيقية.
