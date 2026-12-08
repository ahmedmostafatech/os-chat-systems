add_library(shm_mock_core STATIC mock_core.cpp shm_session.cpp SharedMemBackend.cpp)
target_include_directories(shm_mock_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(shm_mock_core PUBLIC common_headers Threads::Threads)
