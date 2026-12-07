cmake_minimum_required(VERSION 3.16)
project(os_chat_systems LANGUAGES CXX)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(common_headers INTERFACE)
target_include_directories(common_headers INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/common")

find_package(Threads REQUIRED)
add_subdirectory(shm)

# Other folders will get their own CMakeLists.txt when code is added.
if(EXISTS "${CMAKE_SOURCE_DIR}/socket/CMakeLists.txt")
    add_subdirectory(socket)
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/gui/CMakeLists.txt")
    add_subdirectory(gui)
endif()
