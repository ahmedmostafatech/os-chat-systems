add_library(shm_mock_core STATIC
    mock_core.cpp
    shm_session.cpp
    SharedMemBackend.cpp
)
target_include_directories(shm_mock_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(shm_mock_core PUBLIC common_headers Threads::Threads)

if(WIN32)
    add_library(shm_core STATIC
        shm_core_win.cpp
        shm_session.cpp
        SharedMemBackend.cpp
    )
    target_include_directories(shm_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(shm_core PUBLIC common_headers Threads::Threads)

    add_executable(chat_shm_cli cli_shm_test.cpp)
    target_link_libraries(chat_shm_cli PRIVATE shm_core)
else()
    add_executable(chat_shm_cli cli_shm_test.cpp)
    target_link_libraries(chat_shm_cli PRIVATE shm_mock_core)
endif()
