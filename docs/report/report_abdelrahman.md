# Abdelrahman Report (Shared Memory Core)

## What I did
- I worked on the **Shared Memory Core** part (not the Session layer).
- I created `shm/shm_core_win.cpp` and implemented the Core functions defined in `shm/shm_core.h`.
- Implemented functions: `core_init`, `core_close`, `core_registry_add`, `core_registry_remove`, `core_registry_list`, `core_registry_get_slot`, `core_mailbox_push`, `core_mailbox_pop`.
- I used the Win32 API (File Mapping + Mutex + Semaphore).
- I updated `shm/CMakeLists.txt` so the project builds the new Core file.
- I built the project successfully with no errors.

## How it works (simple)
- `core_init/core_close`: creates/opens and closes the shared memory and synchronization objects.
- `core_registry_*`: adds/removes users and returns the active users list.
- `core_mailbox_push/pop`: sends and receives messages safely between processes.

## Smoke test
- I ran a small local smoke test for the Core (init, add user, push message, pop message, remove user, close).
- Result: success (`slot=0`, `count=1`, `pushed=1`, `pop=success`, `text=hello`, `ok`).

## Screenshot
![Core smoke test](../screenshots/core_smoke_test.png)

## Note
- This is only the Core part. The Session/GUI integration will be completed by the Session owner.
