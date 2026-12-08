add_library(shm_mock_core STATIC mock_core.cpp)
target_include_directories(shm_mock_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(shm_mock_core PUBLIC common_headers Threads::Threads)

add_library(shm_core_win STATIC shm_core_win.cpp)
target_include_directories(shm_core_win PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(shm_core_win PUBLIC common_headers Threads::Threads)
